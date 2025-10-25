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
// Created by WangYunlai on 2022/07/01.
//

#pragma once

#include "sql/operator/physical_operator.h"
#include "sql/expr/expression_tuple.h"

/**
 * @brief Order By 物理算子
 * @ingroup PhysicalOperator
 */
class OrderByPhysicalOperator : public PhysicalOperator
{
public:
  OrderByPhysicalOperator(vector<pair<unique_ptr<Expression>, bool>> &&order_by, const string& base_dir);

  virtual ~OrderByPhysicalOperator() = default;

  PhysicalOperatorType type() const override { return PhysicalOperatorType::ORDER_BY; }
  OpType               get_op_type() const override { return OpType::ORDERBY; }

  // virtual double calculate_cost(
  //     LogicalProperty *prop, const vector<LogicalProperty *> &child_log_props, CostModel *cm) override
  // {
  //   return (cm->cpu_op()) * prop->get_card();
  // }

  RC open(Trx *trx) override;
  RC next() override;
  RC close() override;

  int cell_num() const { return tuples_.size(); }

  Tuple *current_tuple() override;

private:
  string file_name(int batch_index) const { return base_dir_ + "/" + rand_name_ + "_" + to_string(batch_index) + ".order"; }
  
  // Helper functions for external sorting
  RC dump_batch_to_file(int batch_index);
  RC load_next_batch();
  RC merge_sorted_batches_to_file();
  RC serialize_value(const Value &value, std::ofstream &ofs);
  RC deserialize_value(Value &value, AttrType type, std::ifstream &ifs);
  int compare_tuples(const vector<Value> &a, const vector<Value> &b);

  vector<pair<unique_ptr<Expression>, bool>> order_by_;
  vector<vector<Value>> tuples_;  // Current batch of tuples (max batch_size_)
  int current_emit_index_;
  const int batch_size_ = 8192*2;
  int batch_num_;  // Number of sorted batches on disk
  int current_loading_batch_index_;  // Which batch we are currently loading from
  int merged_batch_num_;  // Number of merged batches (for final result)
  string rand_name_;
  string base_dir_;
  vector<AttrType> record_types_;
  int total_tuple_count_ = 0;
  vector<TupleCellSpec> tuple_specs_;
  ValueListTuple current_value_list_tuple_;  // Reusable tuple for current output
  bool is_merged_;  // Whether batches have been merged
  string merged_file_prefix_;  // Prefix for merged result files
};
