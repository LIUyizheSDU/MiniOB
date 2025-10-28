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
// Created by WangYunlai on 2022/6/27.
//

#include "sql/operator/update_physical_operator.h"
#include "common/log/log.h"
#include "storage/table/table.h"
#include "storage/table/view.h"
#include "storage/trx/trx.h"

RC UpdatePhysicalOperator::open(Trx *trx)
{
  if (children_.empty()) {
    return RC::SUCCESS;
  }

  unique_ptr<PhysicalOperator> &child = children_[0];

  RC rc = child->open(trx);
  if (rc != RC::SUCCESS) {
    LOG_WARN("failed to open child operator: %s", strrc(rc));
    return rc;
  }

  trx_ = trx;


  
//  for (Record &record : records_) {
//     Record new_record;
//     rc = table_->modify_record(static_cast<int>(values_.size()), values_.data(), attrs_, new_record, record);
//     if (rc != RC::SUCCESS) {
//       LOG_WARN("failed to modify record: %s", strrc(rc));
//       return rc;
//     }
//     vector<Value> old_values;
//     vector<Value> new_values;
//     rc = trx_->update_record(table_, record, new_record, old_values, new_values);
//     if (rc != RC::SUCCESS) {
//       LOG_WARN("failed to update record: %s", strrc(rc));
//       return rc;
//     }
//  }
  if( table_->is_view()) {
    View * view = static_cast<View *>(table_);
    TableMeta view_meta = view->table_meta();
    unordered_set<string> basetables;
    vector<string> final_attrs;
    for(string & attr_name : attrs_) {
      string base_table_name = view->find_base_table_name(attr_name);
      if(base_table_name.empty()) {
        LOG_WARN("cannot find base table for attribute %s", attr_name.c_str());
        return RC::INVALID_ARGUMENT;
      }
      string base_table_field_name = view->find_base_table_field_name(attr_name);
      if(base_table_field_name.empty()) {
        LOG_WARN("cannot find base table field name for attribute %s", attr_name.c_str());
        return RC::INVALID_ARGUMENT;
      }
      basetables.insert(base_table_name);
      final_attrs.push_back(base_table_field_name);
    }

    if(basetables.size()>1) {
      LOG_WARN("cannot update view involving multiple base tables");
      return RC::UNSUPPORTED;
    }
    string base_table_name = *basetables.begin();

    Table* base_table = view->get_base_table(base_table_name);
    int table_idx = view->get_base_table_index(base_table_name);
    if(base_table == nullptr || table_idx == -1) {
      LOG_WARN("cannot find base table %s", base_table_name.c_str());
      return RC::INVALID_ARGUMENT;
    }

    // 从view的records_中提取出base_table的records
    unordered_set<RID, RIDHash> base_rids;
     while (OB_SUCC(rc = child->next())) {
      Tuple *tuple = child->current_tuple();
      if (nullptr == tuple) {
        LOG_WARN("failed to get current record: %s", strrc(rc));
        return rc;
      }

      RowTuple *row_tuple = static_cast<RowTuple *>(tuple);
      vector<RID> rids = row_tuple->rids();
      // ASSERT(rids.size()<= table_idx+1, "rids size should be greater than table idx");
      if(rids.size()<= table_idx) {
        LOG_WARN("rids size %zu is not enough for table idx %d", rids.size(), table_idx);
        return RC::INTERNAL;
      }
      base_rids.insert(rids[table_idx]);
    }
    if(rc != RC::RECORD_EOF) {
      LOG_WARN("failed to get all records from child operator: %s", strrc(rc));
      return rc;
    }
    vector<Value> values_;
    for (const auto &expr : expressions_) {
      Value value;
      rc = expr->try_get_value(value);
      if (rc != RC::SUCCESS) {
        if(rc== RC::RECORD_EOF) {
          value.set_null();
        }
        else
        {
          LOG_WARN("failed to evaluate expression: %s", strrc(rc));
          return rc;
        }
      
      }
      if(expr->type()==ExprType::SUBQUERY) {
        rc = expr->try_get_value(value);
        if(rc!=RC::RECORD_EOF)
        {
          LOG_WARN("subquery in update must return only one row");
          return RC::SUBQUERY_INVALID_ROW_NUM;
        }
      }
      if(value.length()>65535){
        LOG_WARN("value length exceeds limit: %d", value.length());
        return RC::INVALID_ARGUMENT;
      }
      values_.emplace_back(std::move(value));
    }

    for(int i=0;i<attrs_.size();i++) {
      const FieldMeta *field = table_->table_meta().field(attrs_[i].c_str());
      if(!field->nullable()) {
        if(values_[i].attr_type()==AttrType::NULLS) {
          LOG_WARN("not nullable field %s cannot be null", field->name());
          return RC::SUBQUERY_INVALID_ROW_NUM; //这里为了方便报错，返回这个return code
        }
      }
    }
  
    // return RC::UNIMPLEMENTED;
    

    for(auto it = base_rids.begin(); it!=base_rids.end(); ++it) {
      Record record;
      rc = base_table->get_record(*it, record);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to get record from base table: %s", strrc(rc));
        return rc;
      }
      records_.emplace_back(std::move(record));
    }
    child->close();
    if(records_.empty()) {
      LOG_WARN("no records to update");
      return RC::SUCCESS; // 没有记录需要更新
    }
    vector<Record> new_records;
    vector<Record> new_records2;
    vector<Record> new_records3;
    vector<Record> records2;
    vector<Record> records3;
    for (Record &record : records_) {
        Record new_record;
        rc = base_table->modify_record(static_cast<int>(values_.size()), values_.data(), final_attrs, new_record, record);
        if (rc != RC::SUCCESS) {
          LOG_WARN("failed to modify record: %s", strrc(rc));
          return rc;
        }
        new_records.push_back(new_record);
    }
    new_records2 = new_records;
    new_records3 = new_records;
    records2 = records_;
    records3 = records_;
    int nums=0;
    vector<bool> undelete_flags(records_.size(), false);
    rc = base_table->check_unique_index(records_, new_records,nums,undelete_flags);
    nums = nums -1;
    base_table->rollback_unique_index(records2, new_records2,nums,undelete_flags);
    if (rc != RC::SUCCESS) {
      LOG_WARN("unique index check failed: %s", strrc(rc));
      return rc;
    }
    
    for(int i=0;i<records_.size();i++) {
      Record &old_record = records3[i];
      Record &new_record = new_records3[i];
      vector<Value> old_values;
      vector<Value> new_values;
      rc = trx_->update_record(base_table, old_record, new_record, old_values, new_values);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to update record: %s", strrc(rc));
        return rc;
      }
    }



  } else {
    while (OB_SUCC(rc = child->next())) {
    Tuple *tuple = child->current_tuple();
    if (nullptr == tuple) {
      LOG_WARN("failed to get current record: %s", strrc(rc));
      return rc;
    }

    RowTuple *row_tuple = static_cast<RowTuple *>(tuple);
    Record   &record    = row_tuple->record();
    records_.emplace_back(std::move(record));
  }

  child->close();
  if(rc != RC::RECORD_EOF) {
    LOG_WARN("failed to get all records from child operator: %s", strrc(rc));
    return rc;
  }

  // return RC::UNIMPLEMENTED;
  if(records_.empty()) {
    LOG_WARN("no records to update");
    return RC::SUCCESS; // 没有记录需要更新
  }

  vector<Value> values_;
  for (const auto &expr : expressions_) {
    Value value;
    rc = expr->try_get_value(value);
    if (rc != RC::SUCCESS) {
      if(rc== RC::RECORD_EOF) {
        value.set_null();
      }
      else
      {
        LOG_WARN("failed to evaluate expression: %s", strrc(rc));
        return rc;
      }
    
    }
    if(expr->type()==ExprType::SUBQUERY) {
      rc = expr->try_get_value(value);
      if(rc!=RC::RECORD_EOF)
      {
        LOG_WARN("subquery in update must return only one row");
        return RC::SUBQUERY_INVALID_ROW_NUM;
      }
    }
    if(value.length()>65535){
      LOG_WARN("value length exceeds limit: %d", value.length());
      return RC::INVALID_ARGUMENT;
    }
    values_.emplace_back(std::move(value));
  }

  for(int i=0;i<attrs_.size();i++) {
    const FieldMeta *field = table_->table_meta().field(attrs_[i].c_str());
    if(!field->nullable()) {
      if(values_[i].attr_type()==AttrType::NULLS) {
        LOG_WARN("not nullable field %s cannot be null", field->name());
        return RC::SUBQUERY_INVALID_ROW_NUM; //这里为了方便报错，返回这个return code
      }
    }
  }
  
  vector<Record> new_records;
  vector<Record> new_records2;
  vector<Record> new_records3;
  vector<Record> records2;
  vector<Record> records3;
  for (Record &record : records_) {
      Record new_record;
      rc = table_->modify_record(static_cast<int>(values_.size()), values_.data(), attrs_, new_record, record);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to modify record: %s", strrc(rc));
        return rc;
      }
      new_records.push_back(new_record);
  }
  new_records2 = new_records;
    new_records3 = new_records;
    records2 = records_;
    records3 = records_;
    int nums=0;
    vector<bool> undelete_flags(records_.size(), false);
    rc = table_->check_unique_index(records_, new_records,nums,undelete_flags);
    nums = nums -1;
    table_->rollback_unique_index(records2, new_records2,nums,undelete_flags);
    if (rc != RC::SUCCESS) {
      LOG_WARN("unique index check failed: %s", strrc(rc));
      return rc;
    }
    
    for(int i=0;i<records_.size();i++) {
      Record &old_record = records3[i];
      Record &new_record = new_records3[i];
      vector<Value> old_values;
      vector<Value> new_values;
      rc = trx_->update_record(table_, old_record, new_record, old_values, new_values);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to update record: %s", strrc(rc));
        return rc;
      }
    }
  }
  

  return RC::SUCCESS;
}

RC UpdatePhysicalOperator::next()
{
  return RC::RECORD_EOF;
}

RC UpdatePhysicalOperator::close()
{
  return RC::SUCCESS;
}
