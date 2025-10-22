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
// Created by Wangyunlai on 2022/6/5.
//

#pragma once

#include "common/sys/rc.h"
#include "sql/stmt/stmt.h"
#include "storage/field/field.h"
#include "sql/parser/expression_binder.h"

/**
 * @brief 表示select语句
 * @ingroup Statement
 */
class UnionStmt : public Stmt
{
public:
  UnionStmt(vector<Stmt*> select_stmts, vector<bool> is_all)
    : select_stmts_(std::move(select_stmts)), is_all_(std::move(is_all)) {}
  ~UnionStmt() override;

  StmtType type() const override { return StmtType::UNION; }

public:
  static RC create(Db *db, UnionSqlNode &union_sql, Stmt *&stmt);

public:
    vector<Stmt*> &select_stmts()  { return select_stmts_; }
    vector<bool> &is_all()  { return is_all_; }


private:
  vector<Stmt*> select_stmts_;
  vector<bool> is_all_;
};
