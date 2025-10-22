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

#pragma once

#include "sql/stmt/stmt.h"

struct AlterTableSqlNode;
class Table;
class FieldMeta;

/**
 * @brief 创建索引的语句
 * @ingroup Statement
 */
class AlterTableStmt : public Stmt
{
public:
  AlterTableStmt(   const AlterTableSqlNode &sql_node);
  virtual ~AlterTableStmt() = default;

  StmtType type() const override { return StmtType::ALTER_TABLE; }

   const  string&                 table_name() const { return table_name_; }
  const string          &old_attr_name() const { return old_attr_name_; }
  ALTER_TYPE             alter_type() const { return alter_type_; }
  const string          &new_table_name() const { return new_table_name_; }
  const AttrInfoSqlNode &attr_info() const { return attr_info_; }

public:
  static RC create(Db *db, const AlterTableSqlNode &create_index, Stmt *&stmt);

private:
  string         table_name_;
  ALTER_TYPE      alter_type_;
  string          old_attr_name_;   ///< 用于删除或修改列
  string          new_table_name_;  ///< 用于重命名表
  AttrInfoSqlNode attr_info_;       ///< 用于添加或修改列
};
