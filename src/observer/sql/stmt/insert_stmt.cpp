/* Copyright (c) 2021OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

//
// Created by Wangyunlai on 2022/5/22.
//

#include "sql/stmt/insert_stmt.h"
#include "common/log/log.h"
#include "storage/db/db.h"
#include "storage/table/table.h"
#include "sql/expr/expression.h"

InsertStmt::InsertStmt(Table *table, const Value *values, int value_amount, vector<string> &attr_names)
    : table_(table), values_(values), value_amount_(value_amount), attr_names_(attr_names)
{}

RC InsertStmt::create(Db *db, const InsertSqlNode &inserts, Stmt *&stmt)
{
  const char *table_name = inserts.relation_name.c_str();
  if (nullptr == db || nullptr == table_name || inserts.expressions.empty()) {
    LOG_WARN("invalid argument. db=%p, table_name=%p, value_num=%d",
        db, table_name, static_cast<int>(inserts.expressions.size()));
    return RC::INVALID_ARGUMENT;
  }

  // check whether the table exists
  Table *table = db->find_table(table_name);
  if (nullptr == table) {
    LOG_WARN("no such table. db=%s, table_name=%s", db->name(), table_name);
    return RC::SCHEMA_TABLE_NOT_EXIST;
  }
  InsertSqlNode& inserts_nonconst = const_cast<InsertSqlNode&>(inserts);
  for(const auto& expr:inserts.expressions) {
    Value value;
    RC rc = expr->try_get_value(value);
    if(rc!=RC::SUCCESS) {
      LOG_WARN("failed to get insert value");
      return rc;
    }
    inserts_nonconst.values.push_back(value);
  }

  for(const Value& value:inserts.values) {
    if(value.length()>65535) {
      return RC::INVALID_ARGUMENT;
    }
  }
  if (inserts.attr_names.size() && inserts.attr_names.size() != inserts.values.size()) {
    LOG_WARN("attribute names size and values size mismatch. attr names size=%d, values size=%d",
             static_cast<int>(inserts.attr_names.size()), static_cast<int>(inserts.values.size()));
    return RC::INVALID_ARGUMENT;
  }

  // check the fields number
  const Value *value_data = inserts.values.data();
  const int        value_num  = static_cast<int>(inserts.values.size());
  const TableMeta &table_meta = table->table_meta();
  const int        field_num  = table_meta.field_num() - table_meta.sys_field_num();
  if (inserts.attr_names.empty() && field_num != value_num+1) { // +1 for null bitmap
    LOG_WARN("schema mismatch. value num=%d, field num in schema=%d", value_num, field_num);
    return RC::SCHEMA_FIELD_MISSING;
  }

  // everything alright

  stmt = new InsertStmt(table, value_data, value_num, const_cast<vector<string>&>(inserts.attr_names));

  return RC::SUCCESS;
}
