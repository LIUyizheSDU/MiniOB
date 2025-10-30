/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

//
// Created by Wangyunlai on 2022/6/6.
//

#include "sql/stmt/select_stmt.h"
#include "common/lang/string.h"
#include "common/log/log.h"
#include "sql/stmt/filter_stmt.h"
#include "storage/db/db.h"
#include "storage/table/table.h"


using namespace std;
using namespace common;

SelectStmt::~SelectStmt()
{
  if (nullptr != filter_stmt_) {
    delete filter_stmt_;
    filter_stmt_ = nullptr;
  }
  if(nullptr != having_filter_) {
    delete having_filter_;
    having_filter_ = nullptr;
  }
}

RC SelectStmt::create(Db *db, SelectSqlNode &select_sql, Stmt *&stmt,BinderContext binder_context)
{
  if (nullptr == db) {
    LOG_WARN("invalid argument. db is null");
    return RC::INVALID_ARGUMENT;
  }

  if (select_sql.relations.empty()) {
    for (const auto &expr : select_sql.expressions) {
      Value value;
      RC rc = expr->try_get_value(value);
      if (OB_FAIL(rc)) {
        LOG_INFO("cannot get value from expression. rc=%s", strrc(rc));
        return rc;
      }
    }
    SelectStmt *select_stmt = new SelectStmt();
    select_stmt->query_expressions_.swap(select_sql.expressions);
    stmt                      = select_stmt;
    return RC::SUCCESS;

  }

  BinderContext tmp_binder_context;

  // collect tables in `from` statement
  vector<Table *>                tables;
  vector<string>              table_alias;
  unordered_map<string, Table *> table_map;
  for (size_t i = 0; i < select_sql.relations.size(); i++) {
    const char *table_name = select_sql.relations[i].table_name_.c_str();
    const char *alias_name = select_sql.relations[i].alias_name_.c_str();
    table_alias.push_back(select_sql.relations[i].alias_name_);
    if (nullptr == table_name) {
      LOG_WARN("invalid argument. relation name is null. index=%d", i);
      return RC::INVALID_ARGUMENT;
    }

    Table *table = db->find_table(table_name);
    if (nullptr == table) {
      LOG_WARN("no such table. db=%s, table_name=%s", db->name(), table_name);
      return RC::SCHEMA_TABLE_NOT_EXIST;
    }

    tmp_binder_context.add_table(table);
    binder_context.add_table(table);
    if(*alias_name) {
      if(tmp_binder_context.count_alias(alias_name)) {
        LOG_WARN("alias name already exists: %s", alias_name);
        return RC::SCHEMA_TABLE_NOT_EXIST;
      }
      tmp_binder_context.add_alias(alias_name, table_name);
      binder_context.add_alias(alias_name, table_name);
    }
    tables.push_back(table);
    table_map.insert({table_name, table});
  }

  // collect query fields in `select` statement
  vector<unique_ptr<Expression>> bound_expressions;
  ExpressionBinder expression_binder(tmp_binder_context);
  
  for (unique_ptr<Expression> &expression : select_sql.expressions) {
    RC rc = expression_binder.bind_expression(expression, bound_expressions,db);
    if (OB_FAIL(rc)) {
      LOG_INFO("bind expression failed. rc=%s", strrc(rc));
      return rc;
    }
  }

  vector<unique_ptr<Expression>> group_by_expressions;
  for (unique_ptr<Expression> &expression : select_sql.group_by) {
    RC rc = expression_binder.bind_expression(expression, group_by_expressions,db);
    if (OB_FAIL(rc)) {
      LOG_INFO("bind expression failed. rc=%s", strrc(rc));
      return rc;
    }
  }

  vector<pair<unique_ptr<Expression>, bool>> order_by_expressions;
  vector<unique_ptr<Expression>> order_by_expressions_tmp;
  for (auto &[expression, is_asc] : select_sql.order_by) {
    RC rc = expression_binder.bind_expression(expression, order_by_expressions_tmp,db);
    if (OB_FAIL(rc)) {
      LOG_INFO("bind expression failed. rc=%s", strrc(rc));
      return rc;
    }
    order_by_expressions.emplace_back(make_pair(std::move(order_by_expressions_tmp.back()), is_asc));
  }
  

  Table *default_table = nullptr;
  if (tables.size() == 1) {
    default_table = tables[0];
  }

  // create filter statement in `where` statement
  FilterStmt *filter_stmt = nullptr;
  RC          rc          = FilterStmt::create(db,
      default_table,
      &table_map,
      select_sql.conditions.conditions.data(),
      static_cast<int>(select_sql.conditions.conditions.size()),
      filter_stmt,
      binder_context,
      select_sql.conditions.logic_op
    );
  if (rc != RC::SUCCESS) {
    LOG_WARN("cannot construct filter stmt");
    return rc;
  }

  FilterStmt *having_stmt = nullptr;
  if(!select_sql.having.empty()) {
    rc = FilterStmt::create(db,
      default_table,
      &table_map,
      select_sql.having.data(),
      static_cast<int>(select_sql.having.size()),
      having_stmt,
      tmp_binder_context,
      LogicOp::AND_ ,
      true // having clause is always AND
    );
    if (rc != RC::SUCCESS) {
      LOG_WARN("cannot construct having stmt");
      return rc;
    }
  }

  // everything alright
  SelectStmt *select_stmt = new SelectStmt();

  select_stmt->tables_.swap(tables);
  select_stmt->query_expressions_.swap(bound_expressions);
  select_stmt->filter_stmt_ = filter_stmt;
  select_stmt->group_by_.swap(group_by_expressions);
  select_stmt->having_filter_ = having_stmt;
  select_stmt->order_by_.swap(order_by_expressions);
  select_stmt->base_dir_ = db->path();
  select_stmt->table_alias_ = std::move(table_alias);
  select_stmt->limit_ = select_sql.limit;
  stmt                      = select_stmt;
  return RC::SUCCESS;
}
