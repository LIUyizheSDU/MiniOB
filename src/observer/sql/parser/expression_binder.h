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
// Created by Wangyunlai on 2024/05/29.
//

#pragma once

#include "sql/expr/expression.h"
#include <unordered_map>

class BinderContext
{
public:
  BinderContext()          = default;
  virtual ~BinderContext() = default;

  void add_table(Table *table) { query_tables_.push_back(table); }

  void add_alias(const string &alias_name, const string &table_name) { alias2table_[alias_name] = table_name; }

  void alias2table(const char *& alias_name) {
    auto it = alias2table_.find(alias_name);
    if (it != alias2table_.end()) {
      alias_name = it->second.c_str();
    }
  }

  bool count_alias(const char* alias_name) {
    return alias2table_.count(alias_name) > 0;
  }

  Table *find_table(const char *table_name) const;

  const vector<Table *> &query_tables() const { return query_tables_; }

private:
  vector<Table *> query_tables_;
  std::unordered_map<string,string> alias2table_;
};

/**
 * @brief 绑定表达式
 * @details 绑定表达式，就是在SQL解析后，得到文本描述的表达式，将表达式解析为具体的数据库对象
 */
class ExpressionBinder
{
public:
  ExpressionBinder(BinderContext &context) : context_(context) {}
  virtual ~ExpressionBinder() = default;

  RC bind_expression(unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);

private:
  RC bind_star_expression(unique_ptr<Expression> &star_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_unbound_field_expression(
      unique_ptr<Expression> &unbound_field_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_field_expression(unique_ptr<Expression> &field_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_value_expression(unique_ptr<Expression> &value_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_cast_expression(unique_ptr<Expression> &cast_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_tokenize_expression(unique_ptr<Expression> &round_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_length_expression(unique_ptr<Expression> &length_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_round_expression(unique_ptr<Expression> &round_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_date_format_expression(unique_ptr<Expression> &date_format_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_comparison_expression(
      unique_ptr<Expression> &comparison_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_match_expression(
      unique_ptr<Expression> &match_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_conjunction_expression(
      unique_ptr<Expression> &conjunction_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_arithmetic_expression(
      unique_ptr<Expression> &arithmetic_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_aggregate_expression(
      unique_ptr<Expression> &aggregate_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_subquery_expression(
      unique_ptr<Expression> &subquery_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_value_list_expression(unique_ptr<Expression> &value_list_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_alias_expression(unique_ptr<Expression> &alias_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_s2v_expression(unique_ptr<Expression> &alias_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_v2s_expression(unique_ptr<Expression> &alias_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db);
  RC bind_distance_expression(std::unique_ptr<Expression> &expr,
                               std::vector<std::unique_ptr<Expression>> &bound_expressions,
                               Db *db);
private:
  BinderContext &context_;
};
