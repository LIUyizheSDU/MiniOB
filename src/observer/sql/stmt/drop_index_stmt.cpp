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
#include "sql/stmt/drop_index_stmt.h"
#include "event/sql_debug.h"

RC DropIndexStmt::create(Db *db, const DropIndexSqlNode &drop_index, Stmt *&stmt)
{
  if (drop_index.index_name.empty() || drop_index.relation_name.empty()) {
    return RC::INVALID_ARGUMENT;
  }
  stmt = new DropIndexStmt(drop_index.index_name, drop_index.relation_name);
  sql_debug("drop index statement: index name %s, table name %s",
            drop_index.index_name.c_str(), drop_index.relation_name.c_str());
  return RC::SUCCESS;
}




