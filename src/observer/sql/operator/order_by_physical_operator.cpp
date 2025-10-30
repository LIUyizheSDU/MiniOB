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

#include "sql/operator/order_by_physical_operator.h"
#include "common/log/log.h"
#include "storage/record/record.h"
#include "storage/table/table.h"
#include <fstream>
#include <algorithm>
#include <queue>


using namespace std;

OrderByPhysicalOperator::OrderByPhysicalOperator(vector<pair<unique_ptr<Expression>, bool>> &&order_by, const string& base_dir)
  : order_by_(std::move(order_by)), base_dir_(base_dir)
{
    current_emit_index_ = -1;
    batch_num_ = 0;
    current_loading_batch_index_ = 0;
    merged_batch_num_ = 0;
    is_merged_ = false;
    int rand_num = rand();
    rand_name_ = "order_by_tmp_" + to_string(rand_num);
    merged_file_prefix_ = rand_name_ + "_merged";
}

RC OrderByPhysicalOperator::open(Trx *trx)
{
  if (children_.empty()) {
    return RC::SUCCESS;
  }

  PhysicalOperator *child = children_[0].get();
  RC                rc    = child->open(trx);
  if (rc != RC::SUCCESS) {
    LOG_WARN("failed to open child operator: %s", strrc(rc));
    return rc;
  }
  
  // Read tuples from child and collect specs and types from first tuple
  tuples_.clear();
  tuples_.reserve(batch_size_);
  bool first_tuple = true;
  
  while(OB_SUCC(child->next())) {
    Tuple* tuple = child->current_tuple();
    
    // Collect specs and types from the first tuple
    if (first_tuple) {
      int cell_num = tuple->cell_num();
      tuple_specs_.reserve(cell_num);
      record_types_.reserve(cell_num);
      
      for (int i = 0; i < cell_num; i++) {
        TupleCellSpec spec;
        rc = tuple->spec_at(i, spec);
        if (OB_FAIL(rc)) {
          LOG_WARN("failed to get spec at index %d", i);
          return rc;
        }
        tuple_specs_.push_back(spec);
        
        Value value;
        rc = tuple->cell_at(i, value);
        if (OB_FAIL(rc)) {
          LOG_WARN("failed to get cell at index %d", i);
          return rc;
        }
        record_types_.push_back(value.attr_type());
      }
      first_tuple = false;
    }
    
    // Convert tuple to value vector
    vector<Value>* values = new vector<Value>;
    int cell_num = tuple->cell_num();
    values->reserve(cell_num);
    
    for (int i = 0; i < cell_num; i++) {
      Value value;
      rc = tuple->cell_at(i, value);
      if (OB_FAIL(rc)) {
        LOG_WARN("failed to get cell at index %d", i);
        return rc;
      }
      values->push_back(value);
    }
    
    tuples_.push_back(std::move(values));
    total_tuple_count_++;
    
    // If batch is full, sort and dump to file
    if (tuples_.size() >= batch_size_) {
      sort(tuples_.begin(), tuples_.end(),
           [this]( vector<Value> *a,  vector<Value> *b) {
             for (const auto &order : order_by_) {
               Value a_value, b_value;
               OrderValueListTuple a_tuple, b_tuple;
               OrderValueListTuple::make(a, &tuple_specs_, a_tuple);
               OrderValueListTuple::make(b, &tuple_specs_, b_tuple);
               
               RC rc = order.first->get_value(a_tuple, a_value);
               if (OB_FAIL(rc)) {
                 LOG_WARN("failed to get value from tuple a: %s", strrc(rc));
                 ASSERT(false,"failed to get value from tuple while sorting in order_by");
               }
               rc = order.first->get_value(b_tuple, b_value);
               if (OB_FAIL(rc)) {
                 LOG_WARN("failed to get value from tuple b: %s", strrc(rc));
                 ASSERT(false,"failed to get value from tuple while sorting in order_by");
               }
               int cmp_result = a_value.compare(b_value);
               if (cmp_result != 0) {
                 return order.second ? cmp_result < 0 : cmp_result > 0;
               }
             }
             return false; // equal case
           });
      
      rc = dump_batch_to_file(batch_num_);
      if (OB_FAIL(rc)) {
        LOG_WARN("failed to dump batch %d to file", batch_num_);
        return rc;
      }
      batch_num_++;
      for(auto ptr : tuples_) {
        delete ptr;
      }
      tuples_.clear();
    }
  }
  
  // Sort and dump the last batch if not empty
  if (!tuples_.empty()) {
   sort(tuples_.begin(), tuples_.end(),
           [this]( vector<Value> *a,  vector<Value> *b) {
             for (const auto &order : order_by_) {
               Value a_value, b_value;
               OrderValueListTuple a_tuple, b_tuple;
               OrderValueListTuple::make(a, &tuple_specs_, a_tuple);
               OrderValueListTuple::make(b, &tuple_specs_, b_tuple);
               
               RC rc = order.first->get_value(a_tuple, a_value);
               if (OB_FAIL(rc)) {
                 LOG_WARN("failed to get value from tuple a: %s", strrc(rc));
                 ASSERT(false,"failed to get value from tuple while sorting in order_by");
               }
               rc = order.first->get_value(b_tuple, b_value);
               if (OB_FAIL(rc)) {
                 LOG_WARN("failed to get value from tuple b: %s", strrc(rc));
                 ASSERT(false,"failed to get value from tuple while sorting in order_by");
               }
               int cmp_result = a_value.compare(b_value);
               if (cmp_result != 0) {
                 return order.second ? cmp_result < 0 : cmp_result > 0;
               }
             }
             return false; // equal case
           });
    if(batch_num_ == 0) {
      return RC::SUCCESS;
    }
    rc = dump_batch_to_file(batch_num_);
    if (OB_FAIL(rc)) {
      LOG_WARN("failed to dump last batch %d to file", batch_num_);
      return rc;
    }
    batch_num_++;
    for(auto ptr : tuples_) {
      delete ptr;
    }
    tuples_.clear();
  }
  
  // If we have multiple batches, merge them to a single file
  if (batch_num_ > 1) {
    rc = merge_sorted_batches_to_file();
    if (OB_FAIL(rc)) {
      LOG_WARN("failed to merge sorted batches");
      return rc;
    }
    is_merged_ = true;
    current_loading_batch_index_ = 0;
    
    // Delete original batch files after merging
    for (int i = 0; i < batch_num_; i++) {
      string filename = file_name(i);
      std::remove(filename.c_str());
    }
  } else if (batch_num_ == 1) {
    // Only one batch
    is_merged_ = false;
    current_loading_batch_index_ = 0;
  }
  
  // Load first batch
  if (batch_num_ > 0) {
    rc = load_next_batch();
    if (OB_FAIL(rc)) {
      LOG_WARN("failed to load first batch");
      return rc;
    }
  }

  return RC::SUCCESS;
}

RC OrderByPhysicalOperator::next()
{
  current_emit_index_++;
  
  // If still within current batch
  if (current_emit_index_ < static_cast<int>(tuples_.size())) {
    return RC::SUCCESS;
  }

  if(batch_num_ == 0) {
    return RC::RECORD_EOF;
  }
  
  // Current batch exhausted, try to load next batch
  RC rc = load_next_batch();
  if (OB_FAIL(rc)) {
    return rc;
  }
  
  // After loading, check if we have data
  if (tuples_.empty()) {
    return RC::RECORD_EOF;
  }
  
  current_emit_index_ = 0;
  return RC::SUCCESS;
}

RC OrderByPhysicalOperator::close()
{
  if (!children_.empty()) {
    children_[0]->close();
  }
  
  // Delete all temporary sorting files
  if (is_merged_) {
    // Delete merged files
    for (int i = 0; i < merged_batch_num_; i++) {
      string filename = base_dir_ + "/" + merged_file_prefix_ + "_" + to_string(i) + ".order";
      std::remove(filename.c_str());
    }
  } else {
    // Delete original batch files
    for (int i = 0; i < batch_num_; i++) {
      string filename = file_name(i);
      std::remove(filename.c_str());
    }
  }
  for(auto ptr : tuples_) {
    delete ptr;
  }
  tuples_.clear();
  current_emit_index_ = -1;
  current_loading_batch_index_ = 0;
  return RC::SUCCESS;
}
Tuple *OrderByPhysicalOperator::current_tuple()
{
  if (current_emit_index_ < tuples_.size()) {
    OrderValueListTuple::make(tuples_[current_emit_index_], &tuple_specs_, current_value_list_tuple_);
    return &current_value_list_tuple_;
  }
  return nullptr;
}

RC OrderByPhysicalOperator::serialize_value(const Value &value, std::ofstream &ofs)
{
  // Write type
  AttrType type = value.attr_type();
  ofs.write(reinterpret_cast<const char*>(&type), sizeof(AttrType));
  
  // Write null flag
  
  if (type == AttrType::NULLS) {
    return RC::SUCCESS;
  }
  
  // Write value data
  switch (type) {
    case AttrType::INTS: {
      int val = value.get_int();
      ofs.write(reinterpret_cast<const char*>(&val), sizeof(int));
      break;
    }
    case AttrType::FLOATS: {
      float val = value.get_float();
      ofs.write(reinterpret_cast<const char*>(&val), sizeof(float));
      break;
    }
    case AttrType::CHARS:
    case AttrType::TEXTS: {
      int len = value.length();
      ofs.write(reinterpret_cast<const char*>(&len), sizeof(int));
      ofs.write(value.get_string().c_str(), len);
      break;
    }
    case AttrType::BOOLEANS: {
      bool val = value.get_boolean();
      ofs.write(reinterpret_cast<const char*>(&val), sizeof(bool));
      break;
    }
    case AttrType::DATES: {
      int val = value.get_int();
      ofs.write(reinterpret_cast<const char*>(&val), sizeof(int));
      break;
    }
    default:
      LOG_WARN("unsupported type for serialization: %d", type);
      return RC::UNIMPLEMENTED;
  }
  
  return RC::SUCCESS;
}

RC OrderByPhysicalOperator::deserialize_value(Value &value, AttrType type, std::ifstream &ifs)
{
  // Read type
  AttrType stored_type;
  ifs.read(reinterpret_cast<char*>(&stored_type), sizeof(AttrType));
  
  // Read null flag
  if (stored_type == AttrType::NULLS) {
    value.set_null();
    return RC::SUCCESS;
  }
  
  // Read value data
  switch (stored_type) {
    case AttrType::INTS: {
      int val;
      ifs.read(reinterpret_cast<char*>(&val), sizeof(int));
      value.set_int(val);
      break;
    }
    case AttrType::FLOATS: {
      float val;
      ifs.read(reinterpret_cast<char*>(&val), sizeof(float));
      value.set_float(val);
      break;
    }
    case AttrType::CHARS:
    case AttrType::TEXTS: {
      int len;
      ifs.read(reinterpret_cast<char*>(&len), sizeof(int));
      char *str = new char[len + 1];
      ifs.read(str, len);
      str[len] = '\0';
      value.set_string(str, len);
      delete[] str;
      break;
    }
    case AttrType::BOOLEANS: {
      bool val;
      ifs.read(reinterpret_cast<char*>(&val), sizeof(bool));
      value.set_boolean(val);
      break;
    }
    case AttrType::DATES: {
      int val;
      ifs.read(reinterpret_cast<char*>(&val), sizeof(int));
      value.set_date(val);
      break;
    }
    default:
      LOG_WARN("unsupported type for deserialization: %d", stored_type);
      return RC::UNIMPLEMENTED;
  }
  
  return RC::SUCCESS;
}

RC OrderByPhysicalOperator::dump_batch_to_file(int batch_index)
{
  string filename = file_name(batch_index);
  std::ofstream ofs(filename, std::ios::binary);
  
  if (!ofs.is_open()) {
    LOG_WARN("failed to open file for writing: %s", filename.c_str());
    return RC::IOERR_WRITE;
  }
  
  // Write number of tuples
  int num_tuples = tuples_.size();
  ofs.write(reinterpret_cast<const char*>(&num_tuples), sizeof(int));
  
  // Write each tuple
  for (const auto &tuple_values : tuples_) {
    for (const auto &value : *tuple_values) {
      RC rc = serialize_value(value, ofs);
      if (OB_FAIL(rc)) {
        LOG_WARN("failed to serialize value");
        ofs.close();
        return rc;
      }
    }
  }
  
  ofs.close();
  return RC::SUCCESS;
}

RC OrderByPhysicalOperator::load_next_batch()
{
  for(auto ptr : tuples_) {
    delete ptr;
  }
  tuples_.clear();
  
  string filename;
  if (is_merged_) {
    // Load from merged files
    if (current_loading_batch_index_ >= merged_batch_num_) {
      // No more batches
      return RC::RECORD_EOF;
    }
    filename = base_dir_ + "/" + merged_file_prefix_ + "_" + to_string(current_loading_batch_index_) + ".order";
  } else {
    // Load from original batch files
    if (current_loading_batch_index_ >= batch_num_) {
      // No more batches
      return RC::RECORD_EOF;
    }
    filename = file_name(current_loading_batch_index_);
  }
  
  std::ifstream ifs(filename, std::ios::binary);
  
  if (!ifs.is_open()) {
    LOG_WARN("failed to open file for reading: %s", filename.c_str());
    return RC::IOERR_READ;
  }
  
  // Read number of tuples
  int num_tuples;
  ifs.read(reinterpret_cast<char*>(&num_tuples), sizeof(int));
  
  tuples_.reserve(num_tuples);
  
  // Read each tuple
  for (int i = 0; i < num_tuples; i++) {
    vector<Value>* tuple_values = new vector<Value>;
    tuple_values->reserve(record_types_.size());
    
    for (size_t j = 0; j < record_types_.size(); j++) {
      Value value;
      RC rc = deserialize_value(value, record_types_[j], ifs);
      if (OB_FAIL(rc)) {
        LOG_WARN("failed to deserialize value");
        ifs.close();
        return rc;
      }
      tuple_values->push_back(value);
    }
    
    tuples_.push_back(std::move(tuple_values));
  }
  
  ifs.close();
  current_loading_batch_index_++;
  return RC::SUCCESS;
}

int OrderByPhysicalOperator::compare_tuples(vector<Value> *a, vector<Value> *b)
{
  for (const auto &order : order_by_) {
    Value a_value, b_value;
    OrderValueListTuple a_tuple, b_tuple;
    OrderValueListTuple::make(a, &tuple_specs_, a_tuple);
    OrderValueListTuple::make(b, &tuple_specs_, b_tuple);
    
    RC rc = order.first->get_value(a_tuple, a_value);
    if (OB_FAIL(rc)) {
      LOG_WARN("failed to get value from tuple a");
      return 0;
    }
    rc = order.first->get_value(b_tuple, b_value);
    if (OB_FAIL(rc)) {
      LOG_WARN("failed to get value from tuple b");
      return 0;
    }
    
    int cmp_result = a_value.compare(b_value);
    if (cmp_result != 0) {
      return order.second ? cmp_result : -cmp_result;
    }
  }
  return 0;
}

RC OrderByPhysicalOperator::merge_sorted_batches_to_file()
{
  // Priority queue for k-way merge
  struct HeapNode {
    vector<Value>* tuple;
    int batch_index;
    
    bool operator>(const HeapNode &other) const {
      return false;  // Will be overridden by comparator
    }
  };
  
  auto comparator = [this](const HeapNode &a, const HeapNode &b) {
    int cmp = compare_tuples(a.tuple, b.tuple);
    return cmp > 0; // min-heap
  };
  
  std::priority_queue<HeapNode, vector<HeapNode>, decltype(comparator)> pq(comparator);
  
  // Open all batch files
  vector<std::ifstream> batch_files(batch_num_);
  vector<int> batch_tuple_counts(batch_num_);
  vector<int> batch_current_indices(batch_num_, 0);
  
  for (int i = 0; i < batch_num_; i++) {
    string filename = file_name(i);
    batch_files[i].open(filename, std::ios::binary);
    
    if (!batch_files[i].is_open()) {
      LOG_WARN("failed to open batch file: %s", filename.c_str());
      return RC::IOERR_READ;
    }
    
    // Read tuple count
    batch_files[i].read(reinterpret_cast<char*>(&batch_tuple_counts[i]), sizeof(int));
    
    // Load first tuple
    if (batch_tuple_counts[i] > 0) {
      vector<Value>* tuple_values = new vector<Value>;
      tuple_values->reserve(record_types_.size());
      
      for (size_t j = 0; j < record_types_.size(); j++) {
        Value value;
        RC rc = deserialize_value(value, record_types_[j], batch_files[i]);
        if (OB_FAIL(rc)) {
          LOG_WARN("failed to deserialize value from batch %d", i);
          return rc;
        }
        tuple_values->push_back(value);
      }
      
      pq.push({tuple_values, i});
      batch_current_indices[i] = 1;
    }
  }
  
  // Merge all batches and write to new batch files
  merged_batch_num_ = 0;
  vector<vector<Value>*> merged_tuples;
  merged_tuples.reserve(batch_size_);
  
  while (!pq.empty()) {
    HeapNode node = pq.top();
    pq.pop();
    
    merged_tuples.push_back(node.tuple);
    
    // If merged batch is full, write to file
    if (merged_tuples.size() >= batch_size_) {
      string merged_filename = base_dir_ + "/" + merged_file_prefix_ + "_" + to_string(merged_batch_num_) + ".order";
      std::ofstream ofs(merged_filename, std::ios::binary);
      
      if (!ofs.is_open()) {
        LOG_WARN("failed to open merged file for writing: %s", merged_filename.c_str());
        return RC::IOERR_WRITE;
      }
      
      // Write number of tuples
      int num_tuples = merged_tuples.size();
      ofs.write(reinterpret_cast<const char*>(&num_tuples), sizeof(int));
      
      // Write each tuple
      for (const auto &tuple_values : merged_tuples) {
        for (const auto &value : *tuple_values) {
          RC rc = serialize_value(value, ofs);
          if (OB_FAIL(rc)) {
            LOG_WARN("failed to serialize value in merged file");
            ofs.close();
            return rc;
          }
        }
      }
      
      ofs.close();
      merged_batch_num_++;
      for (auto ptr : merged_tuples) {
        delete ptr;
      }
      merged_tuples.clear();
    }
    
    // Load next tuple from the same batch if available
    int batch_idx = node.batch_index;
    if (batch_current_indices[batch_idx] < batch_tuple_counts[batch_idx]) {
      vector<Value>* tuple_values = new vector<Value>;
      tuple_values->reserve(record_types_.size());
      
      for (size_t j = 0; j < record_types_.size(); j++) {
        Value value;
        RC rc = deserialize_value(value, record_types_[j], batch_files[batch_idx]);
        if (OB_FAIL(rc)) {
          LOG_WARN("failed to deserialize value from batch %d", batch_idx);
          return rc;
        }
        tuple_values->push_back(value);
      }
      
      pq.push({tuple_values, batch_idx});
      batch_current_indices[batch_idx]++;
    }
  }
  
  // Write remaining tuples
  if (!merged_tuples.empty()) {
    string merged_filename = base_dir_ + "/" + merged_file_prefix_ + "_" + to_string(merged_batch_num_) + ".order";
    std::ofstream ofs(merged_filename, std::ios::binary);
    
    if (!ofs.is_open()) {
      LOG_WARN("failed to open merged file for writing: %s", merged_filename.c_str());
      return RC::IOERR_WRITE;
    }
    
    // Write number of tuples
    int num_tuples = merged_tuples.size();
    ofs.write(reinterpret_cast<const char*>(&num_tuples), sizeof(int));
    
    // Write each tuple
    for (const auto &tuple_values : merged_tuples) {
      for (const auto &value : *tuple_values) {
        RC rc = serialize_value(value, ofs);
        if (OB_FAIL(rc)) {
          LOG_WARN("failed to serialize value in merged file");
          ofs.close();
          return rc;
        }
      }
    }

    for (auto ptr : merged_tuples) {
      delete ptr;
    }
    merged_tuples.clear();
    
    ofs.close();
    merged_batch_num_++;
  }
  
  // Close all input files
  for (int i = 0; i < batch_num_; i++) {
    batch_files[i].close();
  }
  
  return RC::SUCCESS;
}