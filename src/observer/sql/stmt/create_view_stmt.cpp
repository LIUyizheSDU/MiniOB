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
// Created by Soulter on 2024/11/5.
//

#include "sql/stmt/create_view_stmt.h"
#include "common/log/log.h"
#include "sql/stmt/create_table_stmt.h"
#include "event/sql_debug.h"

#include "sql/parser/parse_defs.h"
#include "sql/stmt/select_stmt.h"
#include <cstddef>

//传入已经create好的select_stmt
RC CreateViewStmt::create(Db *db, CreateViewSqlNode &create_view, Stmt *&stmt, SelectStmt *select_stmt) {
  // create table select


  // if (create_view.sub_select == nullptr) {
  //   return RC::INVALID_ARGUMENT;
  // }



  auto& query_fields = select_stmt->query_expressions();

  if (create_view.attrs_name.size() != 0 && query_fields.size() != create_view.attrs_name.size()) {
    LOG_WARN("select query expr num count doesn't match attr count");
    return RC::INVALID_ARGUMENT;
  }

  // 检查是否有重复的字段名
  unordered_map<string, std::nullptr_t> attr_name_map;
  for (auto &attr_name : create_view.attrs_name) {
    if (attr_name_map.find(attr_name) != attr_name_map.end()) {
      LOG_WARN("duplicate column name in view definition");
      return RC::INVALID_ARGUMENT;
    }
    attr_name_map[attr_name] = nullptr;
  }

  stmt = new CreateViewStmt(create_view.view_name, create_view.description, create_view.attrs_name, select_stmt);
  
  
  return RC::SUCCESS;
}


