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
// Created by Wangyunlai on 2022/07/05.
//

#pragma once

#include "common/lang/string.h"
#include "common/lang/memory.h"
#include "common/lang/unordered_set.h"
#include "common/value.h"
#include "storage/field/field.h"
#include "sql/expr/aggregator.h"
#include "storage/common/chunk.h"
#include "cmath"
#include "storage/tokenizer/jieba_tokenizer.h"
#include "storage/index/full_text_index.h"
class Tuple;

/**
 * @defgroup Expression
 * @brief 表达式
 */

/**
 * @brief 表达式类型
 * @ingroup Expression
 */
enum class ExprType
{
  NONE,
  STAR,                 ///< 星号，表示所有字段
  UNBOUND_FIELD,        ///< 未绑定的字段，需要在resolver阶段解析为FieldExpr
  UNBOUND_AGGREGATION,  ///< 未绑定的聚合函数，需要在resolver阶段解析为AggregateExpr

  FIELD,        ///< 字段。在实际执行时，根据行数据内容提取对应字段的值
  VALUE,        ///< 常量值
  CAST,         ///< 需要做类型转换的表达式
  COMPARISON,   ///< 需要做比较的表达式
  CONJUNCTION,  ///< 多个表达式使用同一种关系(AND或OR)来联结
  ARITHMETIC,   ///< 算术运算
  AGGREGATION,  ///< 聚合运算
  SUBQUERY,
  VALUE_LIST,
  ALIAS,
  NULLPTR,
  TOKENIZE,
  LENGTH,
  MATCH,
  ROUND,
  Str2Vec,
  Vec2Str,
  DATE_FORMAT,
  DISTANCE
};

/**
 * @brief 表达式的抽象描述
 * @ingroup Expression
 * @details 在SQL的元素中，任何需要得出值的元素都可以使用表达式来描述
 * 比如获取某个字段的值、比较运算、类型转换
 * 当然还有一些当前没有实现的表达式，比如算术运算。
 *
 * 通常表达式的值，是在真实的算子运算过程中，拿到具体的tuple后
 * 才能计算出来真实的值。但是有些表达式可能就表示某一个固定的
 * 值，比如ValueExpr。
 *
 * TODO 区分unbound和bound的表达式
 */
class Expression
{
public:
  Expression() = default;

  virtual ~Expression() = default;

  /**
   * @brief 复制表达式
   */
  virtual unique_ptr<Expression> copy() const = 0;

  /**
   * @brief 判断两个表达式是否相等
   */
  virtual bool equal(const Expression &other) const { return false; }
  /**
   * @brief 根据具体的tuple，来计算当前表达式的值。tuple有可能是一个具体某个表的行数据
   */
  virtual RC get_value(const Tuple &tuple, Value &value) const = 0;

  /**
   * @brief 在没有实际运行的情况下，也就是无法获取tuple的情况下，尝试获取表达式的值
   * @details 有些表达式的值是固定的，比如ValueExpr，这种情况下可以直接获取值
   */
  virtual RC try_get_value(Value &value) const { return RC::UNIMPLEMENTED; }

  /**
   * @brief 从 `chunk` 中获取表达式的计算结果 `column`
   */
  virtual RC get_column(Chunk &chunk, Column &column) { return RC::UNIMPLEMENTED; }

  /**
   * @brief 表达式的类型
   * 可以根据表达式类型来转换为具体的子类
   */
  virtual ExprType type() const = 0;

  /**
   * @brief 表达式值的类型
   * @details 一个表达式运算出结果后，只有一个值
   */
  virtual AttrType value_type() const = 0;

  /**
   * @brief 表达式值的长度
   */
  virtual int value_length() const { return -1; }

  /**
   * @brief 表达式的名字，比如是字段名称，或者用户在执行SQL语句时输入的内容
   */
  virtual const char *name() const { return name_.c_str(); }
  virtual void        set_name(string name) { name_ = name; }

  /**
   * @brief 表达式在下层算子返回的 chunk 中的位置
   */
  virtual int  pos() const { return pos_; }
  virtual void set_pos(int pos) { pos_ = pos; }

  /**
   * @brief 用于 ComparisonExpr 获得比较结果 `select`。
   */
  virtual RC eval(Chunk &chunk, vector<uint8_t> &select) { return RC::UNIMPLEMENTED; }

protected:
  /**
   * @brief 表达式在下层算子返回的 chunk 中的位置
   * @details 当 pos_ = -1 时表示下层算子没有在返回的 chunk 中计算出该表达式的计算结果，
   * 当 pos_ >= 0时表示在下层算子中已经计算出该表达式的值（比如聚合表达式），且该表达式对应的结果位于
   * chunk 中 下标为 pos_ 的列中。
   */
  int pos_ = -1;

private:
  string name_;
};

class StarExpr : public Expression
{
public:
  StarExpr() : table_name_() {}
  StarExpr(const char *table_name) : table_name_(table_name) {}
  virtual ~StarExpr() = default;

  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<StarExpr>(table_name_.c_str());
    ptr->set_name(name());
    return ptr;
  }

  ExprType type() const override { return ExprType::STAR; }
  AttrType value_type() const override { return AttrType::UNDEFINED; }

  RC get_value(const Tuple &tuple, Value &value) const override { return RC::UNIMPLEMENTED; }  // 不需要实现

  const char *table_name() const { return table_name_.c_str(); }

private:
  string table_name_;
};

class UnboundFieldExpr : public Expression
{
public:
  UnboundFieldExpr(const string &table_name, const string &field_name)
      : table_name_(table_name), field_name_(field_name)
  {}

  virtual ~UnboundFieldExpr() = default;

  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<UnboundFieldExpr>(table_name_, field_name_);
    ptr->set_name(name());
    return ptr;
  }

  ExprType type() const override { return ExprType::UNBOUND_FIELD; }
  AttrType value_type() const override { return AttrType::UNDEFINED; }

  RC get_value(const Tuple &tuple, Value &value) const override { return RC::INTERNAL; }

  const char *table_name() const { return table_name_.c_str(); }
  const char *field_name() const { return field_name_.c_str(); }

private:
  string table_name_;
  string field_name_;
};

/**
 * @brief 字段表达式
 * @ingroup Expression
 */
class FieldExpr : public Expression
{
public:
  FieldExpr() = default;
  FieldExpr(const Table *table, const FieldMeta *field) : field_(table, field) {}
  FieldExpr(const Field &field) : field_(field) {}

  virtual ~FieldExpr() = default;

  bool equal(const Expression &other) const override;

  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<FieldExpr>(field_);
    ptr->set_alias(alias_);
    ptr->set_name(name());
    return ptr;
  }

  ExprType type() const override { return ExprType::FIELD; }
  AttrType value_type() const override { return field_.attr_type(); }
  int      value_length() const override { return field_.meta()->len(); }

  Field &field() { return field_; }

  const Field &field() const { return field_; }

  const char *table_name() const { return field_.table_name(); }
  const char *field_name() const { return field_.field_name(); }
  const char *alias() const { return alias_.c_str(); }
  void        set_alias(const string &alias) { alias_ = alias; }

  RC get_column(Chunk &chunk, Column &column) override;

  RC get_value(const Tuple &tuple, Value &value) const override;

private:
  Field field_;
  string alias_;
};

/**
 * @brief 常量值表达式
 * @ingroup Expression
 */
class ValueExpr : public Expression
{
public:
  ValueExpr() = default;
  explicit ValueExpr(const Value &value) : value_(value) {}

  virtual ~ValueExpr() = default;

  bool equal(const Expression &other) const override;

  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<ValueExpr>(value_);
    ptr->set_name(name());
    return ptr;
  }

  RC get_value(const Tuple &tuple, Value &value) const override;
  RC get_column(Chunk &chunk, Column &column) override;
  RC try_get_value(Value &value) const override
  {
    value = value_;
    return RC::SUCCESS;
  }

  ExprType type() const override { return ExprType::VALUE; }
  AttrType value_type() const override { return value_.attr_type(); }
  int      value_length() const override { return value_.length(); }

  void         get_value(Value &value) const { value = value_; }
  const Value &get_value() const { return value_; }

private:
  Value value_;
};

/**
 * @brief 类型转换表达式
 * @ingroup Expression
 */
class CastExpr : public Expression
{
public:
  CastExpr(unique_ptr<Expression> child, AttrType cast_type);
  virtual ~CastExpr();

  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<CastExpr>(child_->copy(), cast_type_);
    ptr->set_name(name());
    return ptr;
  }

  ExprType type() const override { return ExprType::CAST; }

  RC get_value(const Tuple &tuple, Value &value) const override;

  RC try_get_value(Value &value) const override;

  AttrType value_type() const override { return cast_type_; }

  unique_ptr<Expression> &child() { return child_; }

  Expression *child_ptr() const { return child_.get(); }

private:
  RC cast(const Value &value, Value &cast_value) const;

private:
  unique_ptr<Expression> child_;      ///< 从这个表达式转换
  AttrType               cast_type_;  ///< 想要转换成这个类型
};

class NullExpr : public Expression
{
public:
  NullExpr()          = default;
  virtual ~NullExpr() = default;

  ExprType type() const override { return ExprType::NULLPTR; }
  AttrType value_type() const override { return AttrType::INTS; }
  int      value_length() const override { return 0; }

  unique_ptr<Expression> copy() const override { return make_unique<NullExpr>(*this); }
  RC                     get_value(const Tuple &tuple, Value &value) const override { return RC::INVALID_ARGUMENT; }
  RC                     try_get_value(Value &value) const override { return RC::INVALID_ARGUMENT; }

private:
};

/**
 * @brief 比较表达式
 * @ingroup Expression
 */
class ComparisonExpr : public Expression
{
public:
  ComparisonExpr(CompOp comp, unique_ptr<Expression> left, unique_ptr<Expression> right);
  virtual ~ComparisonExpr();

  ExprType type() const override { return ExprType::COMPARISON; }
  RC       get_value(const Tuple &tuple, Value &value) const override;
  AttrType value_type() const override { return AttrType::BOOLEANS; }
  CompOp   comp() const { return comp_; }

  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<ComparisonExpr>(comp_, left_ ? left_->copy() : nullptr, right_ ? right_->copy() : nullptr);
    ptr->set_name(name());
    return ptr;
  }

  /**
   * @brief 根据 ComparisonExpr 获得 `select` 结果。
   * select 的长度与chunk 的行数相同，表示每一行在ComparisonExpr 计算后是否会被输出。
   */
  RC eval(Chunk &chunk, vector<uint8_t> &select) override;

  unique_ptr<Expression> &left() { return left_; }
  unique_ptr<Expression> &right() { return right_; }
  Expression             *left_ptr() const { return left_.get(); }
  Expression             *right_ptr() const { return right_.get(); }

  /**
   * 尝试在没有tuple的情况下获取当前表达式的值
   * 在优化的时候，可能会使用到
   */
  RC try_get_value(Value &value) const override;

  /**
   * compare the two tuple cells
   * @param value the result of comparison
   */
  RC compare_value(const Value &left, const Value &right, bool &value) const;

  template <typename T>
  RC compare_column(const Column &left, const Column &right, vector<uint8_t> &result) const;

private:
  CompOp                 comp_;
  unique_ptr<Expression> left_;
  unique_ptr<Expression> right_;
};

/**
 * @brief 联结表达式
 * @ingroup Expression
 * 多个表达式使用同一种关系(AND或OR)来联结
 * 当前miniob仅有AND操作
 */
class ConjunctionExpr : public Expression
{
public:
  enum class Type
  {
    AND,
    OR
  };

public:
  ConjunctionExpr(Type type, vector<unique_ptr<Expression>> &children);
  virtual ~ConjunctionExpr() = default;

  unique_ptr<Expression> copy() const override
  {
    vector<unique_ptr<Expression>> children;
    for (auto &child : children_) {
      children.emplace_back(child->copy());
    }
    auto ptr = make_unique<ConjunctionExpr>(conjunction_type_, children);
    ptr->set_name(name());
    return ptr;
  }

  ExprType type() const override { return ExprType::CONJUNCTION; }
  AttrType value_type() const override { return AttrType::BOOLEANS; }
  RC       get_value(const Tuple &tuple, Value &value) const override;

  Type conjunction_type() const { return conjunction_type_; }

  vector<unique_ptr<Expression>> &children() { return children_; }

private:
  Type                           conjunction_type_;
  vector<unique_ptr<Expression>> children_;
};

/**
 * @brief 算术表达式
 * @ingroup Expression
 */
class ArithmeticExpr : public Expression
{
public:
  enum class Type
  {
    ADD,
    SUB,
    MUL,
    DIV,
    NEGATIVE,
  };

public:
  ArithmeticExpr(Type type, Expression *left, Expression *right);
  ArithmeticExpr(Type type, unique_ptr<Expression> left, unique_ptr<Expression> right);
  virtual ~ArithmeticExpr() = default;

  unique_ptr<Expression> copy() const override
  {
    if (right_) {
      auto ptr = make_unique<ArithmeticExpr>(arithmetic_type_, left_->copy(), right_->copy());
      ptr->set_name(name());
      return ptr;
    } else {
      auto ptr = make_unique<ArithmeticExpr>(arithmetic_type_, left_->copy(), nullptr);
      ptr->set_name(name());
      return ptr;
    }
  }

  bool     equal(const Expression &other) const override;
  ExprType type() const override { return ExprType::ARITHMETIC; }

  AttrType value_type() const override;
  int      value_length() const override
  {
    if (!right_) {
      return left_->value_length();
    }
    return 4;  // sizeof(float) or sizeof(int)
  };

  RC get_value(const Tuple &tuple, Value &value) const override;

  RC get_column(Chunk &chunk, Column &column) override;

  RC try_get_value(Value &value) const override;

  Type arithmetic_type() const { return arithmetic_type_; }

  unique_ptr<Expression> &left() { return left_; }
  unique_ptr<Expression> &right() { return right_; }
  Expression             *left_ptr() const { return left_.get(); }
  Expression             *right_ptr() const { return (right_ ? right_.get() : nullptr); }

private:
  RC calc_value(const Value &left_value, const Value &right_value, Value &value) const;

  RC calc_column(const Column &left_column, const Column &right_column, Column &column) const;

  template <bool LEFT_CONSTANT, bool RIGHT_CONSTANT>
  RC execute_calc(const Column &left, const Column &right, Column &result, Type type, AttrType attr_type) const;

private:
  Type                   arithmetic_type_;
  unique_ptr<Expression> left_;
  unique_ptr<Expression> right_;
};

class UnboundAggregateExpr : public Expression
{
public:
  UnboundAggregateExpr(const char *aggregate_name, Expression *child);
  UnboundAggregateExpr(const char *aggregate_name, unique_ptr<Expression> child);
  virtual ~UnboundAggregateExpr() = default;

  ExprType type() const override { return ExprType::UNBOUND_AGGREGATION; }

  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<UnboundAggregateExpr>(aggregate_name_.c_str(), child_->copy());
    ptr->set_name(name());
    return ptr;
  }

  const char *aggregate_name() const { return aggregate_name_.c_str(); }

  unique_ptr<Expression> &child() { return child_; }

  RC       get_value(const Tuple &tuple, Value &value) const override { return RC::INTERNAL; }
  AttrType value_type() const override { return child_->value_type(); }

private:
  string                 aggregate_name_;
  unique_ptr<Expression> child_;
};

class AggregateExpr : public Expression
{
public:
  enum class Type
  {
    COUNT,
    SUM,
    AVG,
    MAX,
    MIN,
  };

public:
  AggregateExpr(Type type, Expression *child);
  AggregateExpr(Type type, unique_ptr<Expression> child);
  virtual ~AggregateExpr() = default;

  bool equal(const Expression &other) const override;

  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<AggregateExpr>(aggregate_type_, child_->copy());
    ptr->set_name(name());
    return ptr;
  }

  ExprType type() const override { return ExprType::AGGREGATION; }

  AttrType value_type() const override { return child_->value_type(); }
  int      value_length() const override { return child_->value_length(); }

  RC get_value(const Tuple &tuple, Value &value) const override;

  RC get_column(Chunk &chunk, Column &column) override;

  Type aggregate_type() const { return aggregate_type_; }

  unique_ptr<Expression> &child() { return child_; }

  const unique_ptr<Expression> &child() const { return child_; }

  unique_ptr<Aggregator> create_aggregator() const;

public:
  static RC type_from_string(const char *type_str, Type &type);

private:
  Type                   aggregate_type_;
  unique_ptr<Expression> child_;
};

class PhysicalOperator;
class LogicalOperator;
class SelectStmt;
class SelectSqlNode;
class ParsedSqlNode;
class Trx;
class SubqueryExpr : public Expression
{
public:
  SubqueryExpr(ParsedSqlNode *select_sql_node) : select_sql_node_(select_sql_node) {}

  ~SubqueryExpr() override;

  ExprType type() const override { return ExprType::SUBQUERY; }

  ParsedSqlNode               *select_sql_node() const { return select_sql_node_; }
  shared_ptr<SelectStmt>       select_stmt() const { return select_stmt_; }
  shared_ptr<LogicalOperator>  logical_operator() const { return logical_operator_; }
  shared_ptr<PhysicalOperator> physical_operator() const { return physical_operator_; }

  void close();
  void set_trx(Trx *trx) { this->trx_ = trx; }

  AttrType value_type() const override;

  unique_ptr<Expression> copy() const override;

  void set_stmt(SelectStmt *stmt);

  void set_logical_oper(LogicalOperator *logical_oper);
  void set_physical_oper(PhysicalOperator *physical_oper);

  RC get_value(const Tuple &tuple, Value &value) const override;
  RC try_get_value(Value &value) const override;

private:
  mutable ParsedSqlNode       *select_sql_node_   = nullptr;  ///< 子查询的SQL语句
  shared_ptr<SelectStmt>       select_stmt_       = nullptr;  ///< 子查询的SELECT语句
  shared_ptr<LogicalOperator>  logical_operator_  = nullptr;  ///< 子查询的逻辑算子
  shared_ptr<PhysicalOperator> physical_operator_ = nullptr;  ///< 子查询的物理算子
  mutable bool                 is_open            = false;
  mutable Trx                 *trx_               = nullptr;
};

class ValueListExpr : public Expression
{
public:
  ValueListExpr() = default;
  ValueListExpr(const vector<Value> &values) : values_(values) {}
  void           swap(vector<Value> &other) { values_.swap(other); }
  ExprType       type() const override { return ExprType::VALUE_LIST; }
  vector<Value> &values() { return values_; }
  AttrType       value_type() const override
  {
    if (values_.empty())
      return AttrType::UNDEFINED;
    else
      return values_[0].attr_type();
  }
  RC get_value(const Tuple &tuple, Value &value) const override
  {
    if (current_get_idx_ < values_.size()) {
      value = values_[current_get_idx_++];
      return RC::SUCCESS;
    }
    current_get_idx_ = 0;
    return RC::RECORD_EOF;
  }
  RC try_get_value(Value &value) const override
  {
    if (current_get_idx_ < values_.size()) {
      value = values_[current_get_idx_++];
      return RC::SUCCESS;
    }
    current_get_idx_ = 0;
    return RC::RECORD_EOF;
  }
  void                   close() const { current_get_idx_ = 0; }
  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<ValueListExpr>(values_);
    ptr->set_name(name());
    return ptr;
  }

private:
  vector<Value> values_;
  mutable int   current_get_idx_ = 0;
};

class AliasExpr : public Expression
{
public:
  AliasExpr(const string &alias_name, unique_ptr<Expression> child) : alias_name_(alias_name), child_(std::move(child))
  {}

  ExprType type() const override { return ExprType::ALIAS; }

  const char *name() const override { return alias_name_.c_str(); }

  AttrType value_type() const override { return child_->value_type(); }

  RC get_value(const Tuple &tuple, Value &value) const override { return child_->get_value(tuple, value); }

  RC try_get_value(Value &value) const override { return child_->try_get_value(value); }

  int value_length() const override { return child_->value_length(); }

  unique_ptr<Expression> &child() { return child_; }
  Expression             *child_ptr() const { return child_.get(); }

  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<AliasExpr>(alias_name_, child_->copy());
    ptr->set_name(name());
    return ptr;
  }

private:
  string                 alias_name_;
  unique_ptr<Expression> child_;
};

class LengthExpr : public Expression
{
public:
  LengthExpr(unique_ptr<Expression> child) : child_(std::move(child)) {}
  virtual ~LengthExpr() = default;

  ExprType type() const override { return ExprType::LENGTH; }

  AttrType value_type() const override { return AttrType::INTS; }

  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<LengthExpr>(child_->copy());
    ptr->set_name(name());
    return ptr;
  }

  RC get_value(const Tuple &tuple, Value &value) const override
  {
    RC rc = child_->get_value(tuple, value);
    if (rc != RC::SUCCESS) {
      return rc;
    }
    if (value.attr_type() != AttrType::CHARS) {
      return RC::INVALID_ARGUMENT;
    }
    int len = value.length();
    value.set_int(len);
    // if (value.is_null()) {
    //   return RC::SUCCESS;
    // }
    // value = Value(static_cast<int64_t>(value.length()));
    return RC::SUCCESS;
  }

  unique_ptr<Expression> &child() { return child_; }

  RC try_get_value(Value &value) const override
  {
    RC rc = child_->try_get_value(value);
    if (rc != RC::SUCCESS) {
      return rc;
    }
    if (value.attr_type() != AttrType::CHARS) {
      return RC::INVALID_ARGUMENT;
    }
    int len = value.length();
    value.set_int(len);
    return RC::SUCCESS;
  }

private:
  unique_ptr<Expression> child_;
};

class RoundExpr : public Expression
{
public:
  RoundExpr(unique_ptr<Expression> child) : child_(std::move(child)) {}
  RoundExpr(unique_ptr<Expression> child, unique_ptr<Expression> decimal_places) : child_(std::move(child)) {
    ASSERT(decimal_places->type() == ExprType::VALUE, "decimal places expression must be a value expression");
    Value tmp;
    decimal_places->try_get_value(tmp);
    ASSERT(tmp.attr_type() == AttrType::INTS, "decimal places expression must be an integer value");
    num = tmp.get_int();
  }
  virtual ~RoundExpr() = default;

  ExprType type() const override { return ExprType::ROUND; }

  AttrType value_type() const override { return AttrType::FLOATS; }

  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<RoundExpr>(child_->copy());
    ptr->set_name(name());
    return ptr;
  }

  unique_ptr<Expression> &child() { return child_; }
  RC get_value(const Tuple &tuple, Value &value) const override
  {
    RC rc = child_->get_value(tuple, value);
    if (rc != RC::SUCCESS) {
      return rc;
    }
    if (value.attr_type() != AttrType::FLOATS) {
      return RC::INVALID_ARGUMENT;
    }
    float rounded = round_to_decimal(value.get_float(), num);
    value.set_float(rounded);
    // if (value.is_null()) {
    //   return RC::SUCCESS;
    // }
    // value = Value(static_cast<int64_t>(value.length()));
    return RC::SUCCESS;
  }

  RC try_get_value(Value &value) const override
  {
    RC rc = child_->try_get_value(value);
    if (rc != RC::SUCCESS) {
      return rc;
    }
    if (value.attr_type() != AttrType::FLOATS) {
      return RC::INVALID_ARGUMENT;
    }
    float rounded = round_to_decimal(value.get_float(), num);
    value.set_float(rounded);
    return RC::SUCCESS;
  }

private:
float round_to_decimal(float num, int decimal_places) const {
    if(decimal_places==0) {
        return std::round(num);
    }
    float factor = std::pow(10.0f, decimal_places);
    return std::round(num * factor) / factor;
}
  unique_ptr<Expression> child_;
  int num = 0;
};

class DateFormatExpr : public Expression
{
public:
  DateFormatExpr( unique_ptr<Expression> date_expr, const string& format ) : date_expr_(date_expr->copy()), format_(format) {}
  DateFormatExpr(unique_ptr<Expression> date_expr, unique_ptr<Expression> format) : date_expr_(std::move(date_expr)) {
    ASSERT(format->type() == ExprType::VALUE, "format expression must be a value expression");
    Value tmp;
    format->try_get_value(tmp);
    ASSERT(tmp.attr_type() == AttrType::CHARS, "format expression must be a string value");
    format_ = tmp.get_string();

  }
  virtual ~DateFormatExpr() = default;
  ExprType               type() const override { return ExprType::DATE_FORMAT; }
  AttrType               value_type() const override { return AttrType::CHARS; }
  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<DateFormatExpr>(date_expr_->copy(), format_);
    ptr->set_name(name());
    return ptr;
  }
  RC get_value(const Tuple &tuple, Value &value) const override
  {
    RC rc = date_expr_->get_value(tuple, value);
    if (rc != RC::SUCCESS) {
      return rc;
    }
    if (value.attr_type() != AttrType::DATES) {
      return RC::INVALID_ARGUMENT;
    }
    string formatted = process_format(value.get_int(), format_);
    value.set_string(formatted.c_str());
    return RC::SUCCESS;
  }
  RC try_get_value(Value &value) const override
  {
    RC rc = date_expr_->try_get_value(value);
    if (rc != RC::SUCCESS) {
      return rc;
    }
    if (value.attr_type() != AttrType::DATES) {
      return RC::INVALID_ARGUMENT;
    }
    string formatted = process_format(value.get_int(), format_);
    value.set_string(formatted.c_str());
    return RC::SUCCESS;
  }

  unique_ptr<Expression> &child() { return date_expr_; }

private:
  string process_format(int date, const string &format) const;
  unique_ptr<Expression> date_expr_;
  string                 format_;
};



class TokenizeExpr : public Expression
{
public:
  TokenizeExpr(string text) : text_(text) {
          tokenizer = JiebaTokenizer::get_instance_ptr();
  }
  
  virtual ~TokenizeExpr() { }

  ExprType type() const override { return ExprType::TOKENIZE; }

  AttrType value_type() const override { return AttrType::CHARS; }

  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<TokenizeExpr>(text_);
    ptr->set_name(name());
    return ptr;
  }

  RC get_value(const Tuple &tuple, Value &value) const override
  {
    return try_get_value(value);
  }

  RC try_get_value(Value &value) const override
  {
    string result;
    string tmp = text_;
    vector<string> tokens;
    RC rc = tokenizer->cut(tmp, tokens);
    if (rc != RC::SUCCESS) {
      return rc;
    }
    result += "[";
    for (size_t i = 0; i < tokens.size(); i++) {
      result += "\"";
      result += tokens[i];
      result += "\"";
      result += (i != tokens.size() - 1) ? ", " : "";
    }
    result += "]";
    value.set_string(result.c_str());
    return rc;
  }

private:
    string text_;
    Tokenizer *tokenizer = nullptr;
};

class MatchExpr : public Expression
{
public:
  MatchExpr(unique_ptr<Expression> child, Value val) : child_(std::move(child)),query(val) {
    ASSERT(val.attr_type() == AttrType::CHARS || val.attr_type() == AttrType::TEXTS, "match query must be a string value");
  }
  virtual ~MatchExpr() = default;

  ExprType type() const override { return ExprType::MATCH; }

  AttrType value_type() const override { return AttrType::FLOATS; }

  void set_index(FullTextIndex* index) { index_ = index; }

  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<MatchExpr>(child_->copy(), query);
    ptr->set_index(index_);
    ptr->set_name(name());
    return ptr;
  }

  RC get_value(const Tuple &tuple, Value &value) const override
  {
    if(index_ == nullptr) {
      return RC::INTERNAL;
    }
    RC rc = child_->get_value(tuple, value);
    if (rc != RC::SUCCESS) {
      return rc;
    }
    if (value.attr_type() != AttrType::TEXTS && value.attr_type() != AttrType::CHARS) {
      return RC::INVALID_ARGUMENT;
    }
    string field_text = value.to_string();
    double score=0;
    string query_str = query.to_string();
    rc = index_->calc_bm25_score(field_text, query_str, score);
    if (rc != RC::SUCCESS) {
      return rc;
    }
    value.set_float(static_cast<float>(score));
    return RC::SUCCESS;
    
  }

  unique_ptr<Expression> &child() { return child_; }

  RC try_get_value(Value &value) const override
  {
   
    return RC::UNSUPPORTED;
  }

private:
  unique_ptr<Expression> child_;
  Value                 query;
  FullTextIndex* index_ = nullptr;
};


class Str2VecExpr : public Expression
{
public:
  Str2VecExpr(unique_ptr<Expression> child) : child_(std::move(child)) {}
  virtual ~Str2VecExpr() = default;

  ExprType type() const override { return ExprType::Str2Vec;}

  AttrType value_type() const override { return AttrType::VECTORS; }

  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<Str2VecExpr>(child_->copy());
    ptr->set_name(name());
    return ptr;
  }

  RC get_value(const Tuple &tuple, Value &value) const override
  {
    child_->get_value(tuple, value);
    // if(value.attr_type() == AttrType::VECTORS) {
    //   return RC::SUCCESS;
    // }
    if (value.attr_type() != AttrType::CHARS) {
      return RC::INVALID_ARGUMENT;
    }
    Value tmp = value;
    Value::cast_to(tmp, AttrType::VECTORS,value);
    return RC::SUCCESS;
  }

  unique_ptr<Expression> &child() { return child_; }

  RC try_get_value(Value &value) const override
  {
    child_->try_get_value(value);
    // if(value.attr_type() == AttrType::VECTORS) {
    //   return RC::SUCCESS;
    // }
    if (value.attr_type() != AttrType::CHARS) {
      return RC::INVALID_ARGUMENT;
    }
    Value tmp = value;
    Value::cast_to(tmp, AttrType::VECTORS,value);
    return RC::SUCCESS;
  }

private:
  unique_ptr<Expression> child_;
};


class Vec2StrExpr : public Expression
{
public:
  Vec2StrExpr(unique_ptr<Expression> child) : child_(std::move(child)) {}
  virtual ~Vec2StrExpr() = default;

  ExprType type() const override { return ExprType::Vec2Str; }

  AttrType value_type() const override { return AttrType::CHARS; }

  unique_ptr<Expression> copy() const override
  {
    auto ptr = make_unique<Vec2StrExpr>(child_->copy());
    ptr->set_name(name());
    return ptr;
  }

  RC get_value(const Tuple &tuple, Value &value) const override
  {
    child_->get_value(tuple, value);
    
    if (value.attr_type() != AttrType::VECTORS) {
      return RC::INVALID_ARGUMENT;
    }
    
    string str_value;
    str_value = value.to_string();
    value.set_string(str_value.c_str());
    return RC::SUCCESS;
  }

  unique_ptr<Expression> &child() { return child_; }

  RC try_get_value(Value &value) const override
  {
    child_->try_get_value(value);
    
    if (value.attr_type() != AttrType::VECTORS) {
      return RC::INVALID_ARGUMENT;
    }
    
    string str_value;
    str_value = value.to_string();
    value.set_string(str_value.c_str());
    return RC::SUCCESS;
  }

private:
  unique_ptr<Expression> child_;
};

class DistanceExpr : public Expression
{
public:
  enum class Metric { EUCLIDEAN, COSINE, DOT };

  // DistanceExpr(std::unique_ptr<Expression> left,
  //              std::unique_ptr<Expression> right,
  //              std::unique_ptr<Expression> metric)
  //   : left_(std::move(left)), right_(std::move(right)), metric_(std::move(metric))
  // {}
  DistanceExpr(std::unique_ptr<Expression> left,
                           std::unique_ptr<Expression> right,
                           std::unique_ptr<Expression> metric)
  : left_(std::move(left)), right_(std::move(right)), metric_(std::move(metric))
{}
  ExprType type() const override { return ExprType::DISTANCE; }

  AttrType value_type() const override { return AttrType::FLOATS; }

  std::unique_ptr<Expression> copy() const override;
  // {
  //   auto ptr = std::make_unique<DistanceExpr>(left_->copy(), right_->copy(), metric_->copy());
  //   ptr->set_name(name());
  //   return ptr;
  // }

  RC get_value(const Tuple &tuple, Value &value) const override;

  RC try_get_value(Value &value) const override;

  std::unique_ptr<Expression> &left()  { return left_;  }
  std::unique_ptr<Expression> &right() { return right_; }
  std::unique_ptr<Expression> &metric() { return metric_; }

private:
  std::unique_ptr<Expression> left_;
  std::unique_ptr<Expression> right_;
  std::unique_ptr<Expression> metric_;   // 常量字符串 'COSINE'|'EUCLIDEAN'|'DOT'

  /* 计算距离 */
  static float compute(const float *a, const float *b, size_t dim, Metric m);
};