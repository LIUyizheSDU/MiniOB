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

#include "common/log/log.h"
#include "common/lang/string.h"
#include "common/lang/ranges.h"
#include "sql/parser/expression_binder.h"
#include "sql/expr/expression_iterator.h"
#include "sql/stmt/select_stmt.h"

using namespace common;

Table *BinderContext::find_table(const char *table_name) const
{
  auto pred = [table_name](Table *table) { return 0 == strcasecmp(table_name, table->name()); };
  auto iter = ranges::find_if(query_tables_, pred);
  if (iter == query_tables_.end()) {
    return nullptr;
  }
  return *iter;
}

////////////////////////////////////////////////////////////////////////////////
static void wildcard_fields(Table *table, vector<unique_ptr<Expression>> &expressions)
{
  const TableMeta &table_meta = table->table_meta();
  const int        field_num  = table_meta.field_num();
  // -1 for null bitmap
  for (int i = table_meta.sys_field_num(); i < field_num-1; i++) {
    Field      field(table, table_meta.field(i));
    FieldExpr *field_expr = new FieldExpr(field);
    field_expr->set_name(field.field_name());
    expressions.emplace_back(field_expr);
  }
}

RC ExpressionBinder::bind_distance_expression(
    std::unique_ptr<Expression> &expr,
    std::vector<std::unique_ptr<Expression>> &bound_expressions,
    Db *db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }

  auto *distance_expr = static_cast<DistanceExpr *>(expr.get());

  /* 绑定左操作数（向量） */
  std::vector<std::unique_ptr<Expression>> child_bounds;
  RC rc = bind_expression(distance_expr->left(), child_bounds, db);
  if (rc != RC::SUCCESS) return rc;
  if (child_bounds.size() != 1) {
    LOG_WARN("distance left child number != 1");
    return RC::INVALID_ARGUMENT;
  }
  if (child_bounds[0].get() != distance_expr->left().get()) {
    distance_expr->left().reset(child_bounds[0].release());
  }
  child_bounds.clear();

  /* 绑定右操作数（向量） */
  rc = bind_expression(distance_expr->right(), child_bounds, db);
  if (rc != RC::SUCCESS) return rc;
  if (child_bounds.size() != 1) {
    LOG_WARN("distance right child number != 1");
    return RC::INVALID_ARGUMENT;
  }
  if (child_bounds[0].get() != distance_expr->right().get()) {
    distance_expr->right().reset(child_bounds[0].release());
  }
  child_bounds.clear();

  /* 绑定度量字符串 */
  rc = bind_expression(distance_expr->metric(), child_bounds, db);
  if (rc != RC::SUCCESS) return rc;
  if (child_bounds.size() != 1) {
    LOG_WARN("distance metric child number != 1");
    return RC::INVALID_ARGUMENT;
  }
  if (child_bounds[0].get() != distance_expr->metric().get()) {
    distance_expr->metric().reset(child_bounds[0].release());
  }

  /* 自身加入结果列表 */
  bound_expressions.emplace_back(std::move(expr));
  return RC::SUCCESS;
}


RC ExpressionBinder::bind_expression(unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }

  switch (expr->type()) {
    case ExprType::STAR: {
      return bind_star_expression(expr, bound_expressions,db);
    } break;

    case ExprType::UNBOUND_FIELD: {
      return bind_unbound_field_expression(expr, bound_expressions,db);
    } break;

    case ExprType::UNBOUND_AGGREGATION: {
      return bind_aggregate_expression(expr, bound_expressions,db);
    } break;

    case ExprType::FIELD: {
      return bind_field_expression(expr, bound_expressions,db);
    } break;

    case ExprType::VALUE: {
      return bind_value_expression(expr, bound_expressions,db);
    } break;

    case ExprType::VALUE_LIST: {
      return bind_value_list_expression(expr, bound_expressions,db);
    }

    case ExprType::CAST: {
      return bind_cast_expression(expr, bound_expressions,db);
    } break;

    case ExprType::COMPARISON: {
      return bind_comparison_expression(expr, bound_expressions,db);
    } break;

    case ExprType::CONJUNCTION: {
      return bind_conjunction_expression(expr, bound_expressions,db);
    } break;

    case ExprType::ARITHMETIC: {
      return bind_arithmetic_expression(expr, bound_expressions,db);
    } break;

    case ExprType::AGGREGATION: {
      ASSERT(false, "shouldn't be here");
    } break;

    case ExprType::SUBQUERY: {
      return bind_subquery_expression(expr, bound_expressions,db);
    } break;
    case ExprType::ALIAS: {
      return bind_alias_expression(expr, bound_expressions,db);
    } 
    case ExprType::NULLPTR: {
      return RC::SUCCESS;
    } break;
    case ExprType::LENGTH: {
      return bind_length_expression(expr, bound_expressions,db);
    } break;
    case ExprType::ROUND: {
      return bind_round_expression(expr, bound_expressions,db);
    } break;
    case ExprType::DATE_FORMAT: {
      return bind_date_format_expression(expr, bound_expressions,db);
    } break;
    case ExprType::TOKENIZE: {
      return bind_tokenize_expression(expr, bound_expressions,db);
    } break;
    case ExprType::MATCH: {
      return bind_match_expression(expr, bound_expressions,db);
    } break;
    case ExprType::Str2Vec: {
      return bind_s2v_expression(expr, bound_expressions,db);
    } break;
    case ExprType::Vec2Str: {
      return bind_v2s_expression(expr, bound_expressions,db);
    } break;
    case ExprType::DISTANCE: {
      return bind_distance_expression(expr, bound_expressions, db);
    } break;
    default: {
      LOG_WARN("unknown expression type: %d", static_cast<int>(expr->type()));
      return RC::INTERNAL;
    }
  }
  return RC::INTERNAL;
}

RC ExpressionBinder::bind_star_expression(
    unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }

  auto star_expr = static_cast<StarExpr *>(expr.get());

  vector<Table *> tables_to_wildcard;

  const char *table_name = star_expr->table_name();
  if (!is_blank(table_name) && 0 != strcmp(table_name, "*")) {
    context_.alias2table(table_name);
    Table *table = context_.find_table(table_name);
    if (nullptr == table) {
      LOG_INFO("no such table in from list: %s", table_name);
      return RC::SCHEMA_TABLE_NOT_EXIST;
    }

    tables_to_wildcard.push_back(table);
  } else {
    const vector<Table *> &all_tables = context_.query_tables();
    tables_to_wildcard.insert(tables_to_wildcard.end(), all_tables.begin(), all_tables.end());
  }

  for (Table *table : tables_to_wildcard) {
    wildcard_fields(table, bound_expressions);
  }

  return RC::SUCCESS;
}

RC ExpressionBinder::bind_unbound_field_expression(
    unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }

  auto unbound_field_expr = static_cast<UnboundFieldExpr *>(expr.get());

  const char *table_name = unbound_field_expr->table_name();
  const char *field_name = unbound_field_expr->field_name();
  const char* alias_name = table_name;
  Table *table = nullptr;
  if (is_blank(table_name)) {
    if (context_.query_tables().size() == 1) {
      table = context_.query_tables()[0];
    }
    else
    {
      for (Table *t : context_.query_tables()) {
        if (t->table_meta().field(field_name) != nullptr) {
          if (table != nullptr) {
            LOG_INFO("ambiguous field: %s", field_name);
            return RC::SCHEMA_FIELD_MISSING;
          }
          table = t;
        }
      }
      if(table==nullptr)
      {
        LOG_INFO("no such table for field: %s", field_name);
        return RC::SCHEMA_TABLE_NOT_EXIST;
      }
    }

    
    
  } else {
    
    context_.alias2table(table_name);
    table = context_.find_table(table_name);
    if (nullptr == table) {
      LOG_INFO("no such table in from list: %s", table_name);
      return RC::SCHEMA_TABLE_NOT_EXIST;
    }
  }

  if (0 == strcmp(field_name, "*")) {
    wildcard_fields(table, bound_expressions);
  } else {
    const FieldMeta *field_meta = table->table_meta().field(field_name);
    if (nullptr == field_meta) {
      LOG_INFO("no such field in table: %s.%s", table_name, field_name);
      return RC::SCHEMA_FIELD_MISSING;
    }

    Field      field(table, field_meta);
    FieldExpr *field_expr = new FieldExpr(field);
    field_expr->set_name(field_name);
    if(strcmp(alias_name,table_name)!=0) {
      string alias_name_str(alias_name);
      field_expr->set_alias(alias_name_str);
    }
    bound_expressions.emplace_back(field_expr);
  }

  return RC::SUCCESS;
}

RC ExpressionBinder::bind_field_expression(
    unique_ptr<Expression> &field_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  bound_expressions.emplace_back(std::move(field_expr));
  return RC::SUCCESS;
}

RC ExpressionBinder::bind_value_expression(
    unique_ptr<Expression> &value_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  bound_expressions.emplace_back(std::move(value_expr));
  return RC::SUCCESS;
}

RC ExpressionBinder::bind_tokenize_expression(
    unique_ptr<Expression> &value_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  bound_expressions.emplace_back(std::move(value_expr));
  return RC::SUCCESS;
}

RC ExpressionBinder::bind_cast_expression(
    unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }

  auto cast_expr = static_cast<CastExpr *>(expr.get());

  vector<unique_ptr<Expression>> child_bound_expressions;
  unique_ptr<Expression>        &child_expr = cast_expr->child();

  RC rc = bind_expression(child_expr, child_bound_expressions,db);
  if (rc != RC::SUCCESS) {
    return rc;
  }

  if (child_bound_expressions.size() != 1) {
    LOG_WARN("invalid children number of cast expression: %d", child_bound_expressions.size());
    return RC::INVALID_ARGUMENT;
  }

  unique_ptr<Expression> &child = child_bound_expressions[0];
  if (child.get() == child_expr.get()) {
    return RC::SUCCESS;
  }

  child_expr.reset(child.release());
  bound_expressions.emplace_back(std::move(expr));
  return RC::SUCCESS;
}

RC ExpressionBinder::bind_match_expression(
    unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }

  MatchExpr * match_expr = static_cast<MatchExpr *>(expr.get());

  vector<unique_ptr<Expression>> child_bound_expressions;
  unique_ptr<Expression>        &child_expr = match_expr->child();

  RC rc = bind_expression(child_expr, child_bound_expressions,db);
  if (rc != RC::SUCCESS) {
    return rc;
  }

  if (child_bound_expressions.size() != 1) {
    LOG_WARN("invalid children number of match expression: %d", child_bound_expressions.size());
    return RC::INVALID_ARGUMENT;
  }

  unique_ptr<Expression> &child = child_bound_expressions[0];
  if (child.get() == child_expr.get()) {
   // return RC::SUCCESS;
  } else {
    child_expr.reset(child.release());
  }
  // todo else
  

  if(child_expr->type() != ExprType::FIELD) {
    LOG_WARN("match expression child must be a field expression");
    return RC::INVALID_ARGUMENT;
  }
  FieldExpr* field_expr = static_cast<FieldExpr*>(child_expr.get());
  string table_name = field_expr->table_name();
  string field_name = field_expr->field_name();

  // set fulltext index
  if(db) {
    Table* table = context_.find_table(table_name.c_str());
    if(table) {
      const IndexMeta* index_meta = table->table_meta().find_fulltext_index_by_field(field_name.c_str());
      if (!index_meta) {
        LOG_WARN("no fulltext index on field %s.%s", table_name.c_str(), field_name.c_str());
        return RC::INVALID_ARGUMENT;
      }
      Index* index = table->find_index(index_meta->name());
      if (!index) {
        LOG_WARN("fulltext index %s not found in table %s", index_meta->name(), table_name.c_str());
        return RC::INVALID_ARGUMENT;
      }
      FullTextIndex* fulltext_index = dynamic_cast<FullTextIndex*>(index);
      if (!fulltext_index) {
        LOG_WARN("index %s is not a fulltext index", index_meta->name());
        return RC::INVALID_ARGUMENT;
      }
      match_expr->set_index(fulltext_index);
    }
  } else {
    LOG_WARN("db is null when binding match expression");
    return RC::INVALID_ARGUMENT;
  }
  bound_expressions.emplace_back(std::move(expr));
  return RC::SUCCESS;
}
RC ExpressionBinder::bind_v2s_expression(
    unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }

  auto cast_expr = static_cast<Vec2StrExpr *>(expr.get());

  vector<unique_ptr<Expression>> child_bound_expressions;
  unique_ptr<Expression>        &child_expr = cast_expr->child();

  RC rc = bind_expression(child_expr, child_bound_expressions,db);
  if (rc != RC::SUCCESS) {
    return rc;
  }

  if (child_bound_expressions.size() != 1) {
    LOG_WARN("invalid children number of cast expression: %d", child_bound_expressions.size());
    return RC::INVALID_ARGUMENT;
  }

  unique_ptr<Expression> &child = child_bound_expressions[0];
  if (child.get() == child_expr.get()) {
    return RC::SUCCESS;
  }

  child_expr.reset(child.release());
  bound_expressions.emplace_back(std::move(expr));
  return RC::SUCCESS;
}
RC ExpressionBinder::bind_s2v_expression(
    unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }

  auto cast_expr = static_cast<Str2VecExpr *>(expr.get());

  vector<unique_ptr<Expression>> child_bound_expressions;
  unique_ptr<Expression>        &child_expr = cast_expr->child();

  RC rc = bind_expression(child_expr, child_bound_expressions,db);
  if (rc != RC::SUCCESS) {
    return rc;
  }

  if (child_bound_expressions.size() != 1) {
    LOG_WARN("invalid children number of cast expression: %d", child_bound_expressions.size());
    return RC::INVALID_ARGUMENT;
  }

  unique_ptr<Expression> &child = child_bound_expressions[0];
  if (child.get() == child_expr.get()) {
    return RC::SUCCESS;
  }

  child_expr.reset(child.release());
  bound_expressions.emplace_back(std::move(expr));
  return RC::SUCCESS;
}
RC ExpressionBinder::bind_length_expression(
    unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }

  auto cast_expr = static_cast<CastExpr *>(expr.get());

  vector<unique_ptr<Expression>> child_bound_expressions;
  unique_ptr<Expression>        &child_expr = cast_expr->child();

  RC rc = bind_expression(child_expr, child_bound_expressions,db);
  if (rc != RC::SUCCESS) {
    return rc;
  }

  if (child_bound_expressions.size() != 1) {
    LOG_WARN("invalid children number of cast expression: %d", child_bound_expressions.size());
    return RC::INVALID_ARGUMENT;
  }

  unique_ptr<Expression> &child = child_bound_expressions[0];
  if (child.get() == child_expr.get()) {
    return RC::SUCCESS;
  }

  child_expr.reset(child.release());
  bound_expressions.emplace_back(std::move(expr));
  return RC::SUCCESS;
}

RC ExpressionBinder::bind_round_expression(
    unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db*db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }

  auto cast_expr = static_cast<CastExpr *>(expr.get());

  vector<unique_ptr<Expression>> child_bound_expressions;
  unique_ptr<Expression>        &child_expr = cast_expr->child();

  RC rc = bind_expression(child_expr, child_bound_expressions,db);
  if (rc != RC::SUCCESS) {
    return rc;
  }

  if (child_bound_expressions.size() != 1) {
    LOG_WARN("invalid children number of cast expression: %d", child_bound_expressions.size());
    return RC::INVALID_ARGUMENT;
  }

  unique_ptr<Expression> &child = child_bound_expressions[0];
  if (child.get() == child_expr.get()) {
    return RC::SUCCESS;
  }

  child_expr.reset(child.release());
  bound_expressions.emplace_back(std::move(expr));
  return RC::SUCCESS;
}


RC ExpressionBinder::bind_date_format_expression(
    unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }

  auto cast_expr = static_cast<CastExpr *>(expr.get());

  vector<unique_ptr<Expression>> child_bound_expressions;
  unique_ptr<Expression>        &child_expr = cast_expr->child();

  RC rc = bind_expression(child_expr, child_bound_expressions,db);
  if (rc != RC::SUCCESS) {
    return rc;
  }

  if (child_bound_expressions.size() != 1) {
    LOG_WARN("invalid children number of cast expression: %d", child_bound_expressions.size());
    return RC::INVALID_ARGUMENT;
  }

  unique_ptr<Expression> &child = child_bound_expressions[0];
  if (child.get() == child_expr.get()) {
    return RC::SUCCESS;
  }

  child_expr.reset(child.release());
  bound_expressions.emplace_back(std::move(expr));
  return RC::SUCCESS;
}

RC ExpressionBinder::bind_comparison_expression(
    unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }

  auto comparison_expr = static_cast<ComparisonExpr *>(expr.get());

  vector<unique_ptr<Expression>> child_bound_expressions;
  unique_ptr<Expression>        &left_expr  = comparison_expr->left();
  unique_ptr<Expression>        &right_expr = comparison_expr->right();
  RC rc = bind_expression(left_expr, child_bound_expressions,db);
  if (rc != RC::SUCCESS) {
    return rc;
  }

  if (child_bound_expressions.size() != 1 && comparison_expr->comp()!= CompOp::EXISTS_OP && comparison_expr->comp()!= CompOp::NOT_EXISTS_OP) {
    LOG_WARN("invalid left children number of comparison expression: %d", child_bound_expressions.size());
    return RC::INVALID_ARGUMENT;
  } else if(child_bound_expressions.size() == 1){
    unique_ptr<Expression> &left = child_bound_expressions[0];
    if (left.get() != left_expr.get()) {
      left_expr.reset(left.release());
    }
    child_bound_expressions.clear();
  }

  rc = bind_expression(right_expr, child_bound_expressions,db);
  if (rc != RC::SUCCESS) {
    return rc;
  }

  if (child_bound_expressions.size() != 1) {
    LOG_WARN("invalid right children number of comparison expression: %d", child_bound_expressions.size());
    return RC::INVALID_ARGUMENT;
  }

  unique_ptr<Expression> &right = child_bound_expressions[0];
  if (right.get() != right_expr.get()) {
    right_expr.reset(right.release());
  }

  bound_expressions.emplace_back(std::move(expr));
  if(left_expr && left_expr->value_type()==AttrType::DATES && right_expr && right_expr->value_type()==AttrType::CHARS) {
    return RC::INVALID_ARGUMENT;
  }
  return RC::SUCCESS;
}

RC ExpressionBinder::bind_conjunction_expression(
    unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }

  auto conjunction_expr = static_cast<ConjunctionExpr *>(expr.get());

  vector<unique_ptr<Expression>>  child_bound_expressions;
  vector<unique_ptr<Expression>> &children = conjunction_expr->children();

  for (unique_ptr<Expression> &child_expr : children) {
    child_bound_expressions.clear();

    RC rc = bind_expression(child_expr, child_bound_expressions,db);
    if (rc != RC::SUCCESS) {
      return rc;
    }

    if (child_bound_expressions.size() != 1) {
      LOG_WARN("invalid children number of conjunction expression: %d", child_bound_expressions.size());
      return RC::INVALID_ARGUMENT;
    }

    unique_ptr<Expression> &child = child_bound_expressions[0];
    if (child.get() != child_expr.get()) {
      child_expr.reset(child.release());
    }
  }

  bound_expressions.emplace_back(std::move(expr));

  return RC::SUCCESS;
}

RC ExpressionBinder::bind_arithmetic_expression(
    unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db*db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }

  auto arithmetic_expr = static_cast<ArithmeticExpr *>(expr.get());

  vector<unique_ptr<Expression>> child_bound_expressions;
  unique_ptr<Expression>        &left_expr  = arithmetic_expr->left();
  unique_ptr<Expression>        &right_expr = arithmetic_expr->right();

  RC rc = bind_expression(left_expr, child_bound_expressions,db);
  if (OB_FAIL(rc)) {
    return rc;
  }

  if (child_bound_expressions.size() != 1) {
    LOG_WARN("invalid left children number of comparison expression: %d", child_bound_expressions.size());
    return RC::INVALID_ARGUMENT;
  }

  unique_ptr<Expression> &left = child_bound_expressions[0];
  if (left.get() != left_expr.get()) {
    left_expr.reset(left.release());
  }

  child_bound_expressions.clear();

  if(arithmetic_expr->right() == nullptr) {
    // 如果是单目运算符
    ASSERT(arithmetic_expr->arithmetic_type() == ArithmeticExpr::Type::NEGATIVE,
           "invalid arithmetic expression type: %d", static_cast<int>(arithmetic_expr->arithmetic_type()));
    bound_expressions.emplace_back(std::move(expr));
    return RC::SUCCESS;
  }
  rc = bind_expression(right_expr, child_bound_expressions,db);
  if (OB_FAIL(rc)) {
    return rc;
  }

  if (child_bound_expressions.size() != 1) {
    LOG_WARN("invalid right children number of comparison expression: %d", child_bound_expressions.size());
    return RC::INVALID_ARGUMENT;
  }

  unique_ptr<Expression> &right = child_bound_expressions[0];
  if (right.get() != right_expr.get()) {
    right_expr.reset(right.release());
  }

  bound_expressions.emplace_back(std::move(expr));
  return RC::SUCCESS;
}

RC check_aggregate_expression(AggregateExpr &expression)
{
  // 必须有一个子表达式
  Expression *child_expression = expression.child().get();
  if (nullptr == child_expression) {
    LOG_WARN("child expression of aggregate expression is null");
    return RC::INVALID_ARGUMENT;
  }

  // 校验数据类型与聚合类型是否匹配
  AggregateExpr::Type aggregate_type   = expression.aggregate_type();
  AttrType            child_value_type = child_expression->value_type();
  switch (aggregate_type) {
    case AggregateExpr::Type::SUM:
    case AggregateExpr::Type::AVG: {
      // 仅支持数值类型
      if (child_value_type != AttrType::INTS && child_value_type != AttrType::FLOATS) {
        LOG_WARN("invalid child value type for aggregate expression: %d", static_cast<int>(child_value_type));
        return RC::INVALID_ARGUMENT;
      }
    } break;

    case AggregateExpr::Type::COUNT:
    case AggregateExpr::Type::MAX:
    case AggregateExpr::Type::MIN: {
      // 任何类型都支持
    } break;
  }

  // 子表达式中不能再包含聚合表达式
  function<RC(unique_ptr<Expression>&)> check_aggregate_expr = [&](unique_ptr<Expression> &expr) -> RC {
    RC rc = RC::SUCCESS;
    if (expr->type() == ExprType::AGGREGATION) {
      LOG_WARN("aggregate expression cannot be nested");
      return RC::INVALID_ARGUMENT;
    }
    rc = ExpressionIterator::iterate_child_expr(*expr, check_aggregate_expr);
    return rc;
  };

  RC rc = ExpressionIterator::iterate_child_expr(expression, check_aggregate_expr);

  return rc;
}

RC ExpressionBinder::bind_aggregate_expression(
    unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }

  auto unbound_aggregate_expr = static_cast<UnboundAggregateExpr *>(expr.get());
  const char *aggregate_name = unbound_aggregate_expr->aggregate_name();
  AggregateExpr::Type aggregate_type;
  RC rc = AggregateExpr::type_from_string(aggregate_name, aggregate_type);
  if (OB_FAIL(rc)) {
    LOG_WARN("invalid aggregate name: %s", aggregate_name);
    return rc;
  }

  unique_ptr<Expression>        &child_expr = unbound_aggregate_expr->child();
  vector<unique_ptr<Expression>> child_bound_expressions;

  if (child_expr->type() == ExprType::STAR && aggregate_type == AggregateExpr::Type::COUNT) {
    ValueExpr *value_expr = new ValueExpr(Value(1));
    child_expr.reset(value_expr);
  } else {
    rc = bind_expression(child_expr, child_bound_expressions,db);
    if (OB_FAIL(rc)) {
      return rc;
    }

    if (child_bound_expressions.size() != 1) {
      LOG_WARN("invalid children number of aggregate expression: %d", child_bound_expressions.size());
      return RC::INVALID_ARGUMENT;
    }

    if (child_bound_expressions[0].get() != child_expr.get()) {
      child_expr.reset(child_bound_expressions[0].release());
    }
  }

  auto aggregate_expr = make_unique<AggregateExpr>(aggregate_type, std::move(child_expr));
  aggregate_expr->set_name(unbound_aggregate_expr->name());
  rc = check_aggregate_expression(*aggregate_expr);
  if (OB_FAIL(rc)) {
    return rc;
  }

  bound_expressions.emplace_back(std::move(aggregate_expr));
  return RC::SUCCESS;
}

RC ExpressionBinder::bind_subquery_expression(
    unique_ptr<Expression> &expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  if (nullptr == expr) {
    return RC::SUCCESS;
  }
  RC rc = RC::SUCCESS;
  auto subquery_expr = static_cast<SubqueryExpr *>(expr.get());
  if(subquery_expr->select_stmt()!=nullptr)
  {
    rc = RC::INVALID_ARGUMENT;
    LOG_WARN("subquery already created stmt");
  }

  Stmt *stmt = nullptr;
  rc = SelectStmt::create(db, subquery_expr->select_sql_node()->selection, stmt, context_);
  if (rc != RC::SUCCESS) {
    LOG_WARN("failed to create subquery stmt. rc=%s", strrc(rc));
    return rc;
  }
  subquery_expr->set_stmt(static_cast<SelectStmt*>(stmt));
  bound_expressions.emplace_back(std::move(expr));
  return rc;
}

RC ExpressionBinder::bind_value_list_expression(
    unique_ptr<Expression> &value_list_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  if (nullptr == value_list_expr) {
    return RC::SUCCESS;
  }
  bound_expressions.emplace_back(std::move(value_list_expr));
  return RC::SUCCESS;
}

RC ExpressionBinder::bind_alias_expression(
    unique_ptr<Expression> &alias_expr, vector<unique_ptr<Expression>> &bound_expressions,Db* db)
{
  auto ptr = static_cast<AliasExpr *>(alias_expr.get());
  unique_ptr<Expression> &child_expr = ptr->child();
  vector<unique_ptr<Expression>> child_bound_expressions;
  RC rc = bind_expression(child_expr, child_bound_expressions,db);
  if (rc != RC::SUCCESS) {
    return rc;
  }

  if (child_bound_expressions.size() != 1) {
    LOG_WARN("invalid children number of alias expression: %d", child_bound_expressions.size());
    return RC::INVALID_ARGUMENT;
  }

  if (child_bound_expressions[0].get() != child_expr.get()) {
    child_expr.reset(child_bound_expressions[0].release());
  }

  bound_expressions.emplace_back(std::move(alias_expr));
  return RC::SUCCESS;
}