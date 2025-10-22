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
// Created by Wangyunlai on 2023/4/25.
//

#include "sql/stmt/alter_table_stmt.h"
#include "common/lang/string.h"
#include "common/log/log.h"
#include "storage/db/db.h"
#include "storage/table/table.h"

using namespace std;
using namespace common;

AlterTableStmt::AlterTableStmt(const AlterTableSqlNode &sql_node)
{
    table_name_ = sql_node.table_name;
    old_attr_name_ = sql_node.old_attr_name;
    alter_type_ = sql_node.alter_type;
    new_table_name_ = sql_node.new_table_name;
    attr_info_ = sql_node.attr_info;
}

RC AlterTableStmt::create(Db *db, const AlterTableSqlNode &alter_table, Stmt *&stmt)
{
  stmt = nullptr;
  Table *table = db->find_table(alter_table.table_name.c_str());
  if (nullptr == table) {
    LOG_WARN("No such table %s", alter_table.table_name.c_str());
    return RC::SCHEMA_TABLE_NOT_EXIST;
  }
  if (alter_table.alter_type == DROP_COLUMN || alter_table.alter_type == CHANGE_COLUMN) {
    const FieldMeta* field_meta = table->table_meta().field(alter_table.old_attr_name.c_str());
    if (field_meta == nullptr) {
      LOG_WARN("No such field %s in table %s", alter_table.old_attr_name.c_str(), alter_table.table_name.c_str());
      return RC::SCHEMA_FIELD_NOT_EXIST;
    }
  }
  if (alter_table.alter_type == ADD_COLUMN) {
    const FieldMeta* field_meta = table->table_meta().field(alter_table.attr_info.name.c_str());
    if (field_meta != nullptr) {
      LOG_WARN("Field %s already exists in table %s", alter_table.attr_info.name.c_str(), alter_table.table_name.c_str());
      return RC::INVALID_ARGUMENT;
    }
  } else if (alter_table.alter_type == RENAME_TABLE) {
    Table *new_table = db->find_table(alter_table.new_table_name.c_str());
    if (nullptr != new_table && new_table != table) {
      LOG_WARN("Table %s already exists", alter_table.new_table_name.c_str());
      return RC::SCHEMA_TABLE_EXIST;
    }
  } else if (alter_table.alter_type == CHANGE_COLUMN) {
    const FieldMeta* field_meta = table->table_meta().field(alter_table.attr_info.name.c_str());
    if (field_meta != nullptr && alter_table.old_attr_name != alter_table.attr_info.name) {
      LOG_WARN("Field %s already exists in table %s", alter_table.attr_info.name.c_str(), alter_table.table_name.c_str());
      return RC::INVALID_ARGUMENT;
    }
  } else if (alter_table.alter_type == DROP_COLUMN) {
    const auto &primary_keys = table->table_meta().primary_keys();
    if (std::find(primary_keys.begin(), primary_keys.end(), alter_table.old_attr_name) != primary_keys.end()) {
      LOG_WARN("Cannot drop column %s because it is part of the primary key", alter_table.old_attr_name.c_str());
      return RC::INVALID_ARGUMENT;
    } else if (table->table_meta().field_num() - table->table_meta().sys_field_num() -1 == 1) {
      LOG_WARN("Cannot drop the only column %s in table %s", alter_table.old_attr_name.c_str(), alter_table.table_name.c_str());
      return RC::INVALID_ARGUMENT;
    }
  }

  stmt = new AlterTableStmt(alter_table);
  return RC::SUCCESS;
}
