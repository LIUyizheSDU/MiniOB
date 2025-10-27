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

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "sql/stmt/stmt.h"
#include "sql/parser/parse_defs.h"
#include "sql/stmt/select_stmt.h"

class Db;

/**
 * @brief 表示创建表的语句
 * @ingroup Statement
 * @details 虽然解析成了stmt，但是与原始的SQL解析后的数据也差不多
 */
class CreateViewStmt : public Stmt
{
public:
  explicit CreateViewStmt(const std::string &view_name, const std::string &view_definition, const std::vector<std::string> &attrs_name, SelectStmt *select_stmt)
      : view_name_(view_name), view_definition_(view_definition), attrs_name_(attrs_name)
  {
    select_stmt_.reset(select_stmt);
  }
  virtual ~CreateViewStmt() = default;

  StmtType type() const override { return StmtType::CREATE_VIEW; }

  const std::string &view_name() const { return view_name_; }
  const std::vector<std::string> &attrs_name() const { return attrs_name_; }
  const std::string &view_definition() const { return view_definition_; }
  std::unique_ptr<SelectStmt>& select_stmt()  { return select_stmt_; }
  std::unique_ptr<PhysicalOperator>& physical_operator() { return select_physical_operator_; }


  static RC            create(Db *db, CreateViewSqlNode &create_view, Stmt *&stmt, SelectStmt *select_stmt);

private:
  std::string view_name_;
  std::string view_definition_;
  std::vector<std::string> attrs_name_;
  std::unique_ptr<SelectStmt> select_stmt_ = nullptr;
  std::unique_ptr<PhysicalOperator> select_physical_operator_ = nullptr;
};