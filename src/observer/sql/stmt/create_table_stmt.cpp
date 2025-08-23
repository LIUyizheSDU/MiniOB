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
// Created by Wangyunlai on 2023/6/13.
//

#include "common/log/log.h"
#include "common/types.h"
#include "sql/stmt/create_table_stmt.h"
#include "event/sql_debug.h"
#include "sql/stmt/select_stmt.h"

RC CreateTableStmt::create(Db *db, const CreateTableSqlNode &create_table, Stmt *&stmt, Stmt* select_stmt)
{
  StorageFormat storage_format = get_storage_format(create_table.storage_format.c_str());
  if (storage_format == StorageFormat::UNKNOWN_FORMAT) {
    return RC::INVALID_ARGUMENT;
  }
  for (const auto &attr : create_table.attr_infos) {
    if(attr.length>65535) {
      return RC::INVALID_ARGUMENT;
    }
  }

  if(create_table.attr_infos.empty() && select_stmt!=nullptr) {
    SelectStmt* select = dynamic_cast<SelectStmt*>(select_stmt);
    if (select == nullptr) {
      return RC::INVALID_ARGUMENT;
    }
    CreateTableSqlNode& create_table_node = const_cast<CreateTableSqlNode&>(create_table);
    for(auto& expr:select->query_expressions())
    {
      AttrInfoSqlNode tmp;
      tmp.name = expr->name();
      tmp.is_nullable = true;
      tmp.length = expr->value_length();
      tmp.type = expr->value_type();
      create_table_node.attr_infos.push_back(tmp);
    }
  }
  else if(select_stmt!=nullptr) {
    SelectStmt* select = dynamic_cast<SelectStmt*>(select_stmt);
    if(select->query_expressions().size()!=create_table.attr_infos.size()) {
      return RC::INVALID_ARGUMENT;
    }
    int i=0;
    for(auto& expr:select->query_expressions())
    {
      if(expr->value_type()!=create_table.attr_infos[i].type) {
        return RC::INVALID_ARGUMENT;
      }
      if(expr->value_length()!=create_table.attr_infos[i].length) {
        return RC::INVALID_ARGUMENT;
      }
      i++;
    }
  }
  
  stmt = new CreateTableStmt(create_table.relation_name, create_table.attr_infos, create_table.primary_keys, storage_format, select_stmt);
  sql_debug("create table statement: table name %s", create_table.relation_name.c_str());
  return RC::SUCCESS;
}

StorageFormat CreateTableStmt::get_storage_format(const char *format_str) {
  StorageFormat format = StorageFormat::UNKNOWN_FORMAT;
  if (strlen(format_str) == 0) {
    format = StorageFormat::ROW_FORMAT;
  } else if (0 == strcasecmp(format_str, "ROW")) {
    format = StorageFormat::ROW_FORMAT;
  } else if (0 == strcasecmp(format_str, "PAX")) {
    format = StorageFormat::PAX_FORMAT;
  } else {
    format = StorageFormat::UNKNOWN_FORMAT;
  }
  return format;
}
