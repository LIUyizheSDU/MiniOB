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

#include "sql/stmt/union_stmt.h"
#include "common/lang/string.h"
#include "common/log/log.h"
#include "sql/stmt/select_stmt.h"
#include "storage/db/db.h"
#include "storage/table/table.h"


using namespace std;
using namespace common;

UnionStmt::~UnionStmt()
{
   for(auto stmt : select_stmts_) {
     delete stmt;
   }
}

RC UnionStmt::create(Db *db, UnionSqlNode &union_sql, Stmt *&stmt)
{
    vector<Stmt*> select_stmts;
    vector<bool> is_all;

    for(auto &select_node : union_sql.select_nodes) {
      Stmt* select_stmt;
      RC rc = SelectStmt::create(db, select_node, select_stmt);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to create select stmt. rc=%d:%s", rc, strrc(rc));
        return rc;
      }
      select_stmts.push_back(select_stmt);
    }
    
    is_all = union_sql.is_all;

    UnionStmt* union_stmt = new UnionStmt(std::move(select_stmts), std::move(is_all));
    stmt = union_stmt;
    return RC::SUCCESS;
}
