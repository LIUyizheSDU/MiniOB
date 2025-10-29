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
// Created by WangYunlai on 2021/6/9.
//

#include "sql/operator/insert_physical_operator.h"
#include "sql/stmt/insert_stmt.h"
#include "storage/table/table.h"
#include "storage/table/view.h"
#include "storage/trx/trx.h"
#include "set"

using namespace std;

InsertPhysicalOperator::InsertPhysicalOperator(Table *table, vector<Value> &&values,vector<string> &attr_names)
    : table_(table), values_(std::move(values)), attr_names_(attr_names)
{}

RC InsertPhysicalOperator::open(Trx *trx)
{
  Record record;
  RC rc = RC::SUCCESS;
  if(table_->is_view()) {
    View* view = static_cast<View*>(table_);
    if(view->has_aggregate()) {
      LOG_WARN("cannot insert into view with aggregate functions");
      return RC::INVALID_ARGUMENT;
    }
    if(view->has_expr()) {
      LOG_WARN("cannot insert into view with expression fields");
      return RC::INVALID_ARGUMENT;
    }
    if( attr_names_.empty()) {

      vector<string> final_attr_names;
      const vector<Table*>& base_tables = view->base_tables();
      if(base_tables.size()!=1) {
        LOG_WARN("cannot insert into view with multiple base tables");
        return RC::INVALID_ARGUMENT;
      }
      Table* base_table = base_tables[0];
      const TableMeta& view_meta = view->table_meta();
      const vector<FieldMeta>* view_fields = view_meta.field_metas();
      for(size_t i=0;i<view_fields->size()-1;i++) {
        FieldMeta field = view_fields->at(i);
        string base_field_name = view->find_base_table_field_name(field.name());
        if(base_field_name.empty()) {
          LOG_WARN("cannot find base field for view field %s", field.name());
          return RC::INVALID_ARGUMENT;
        }
        final_attr_names.push_back(base_field_name);
      }
      rc = base_table->make_record(static_cast<int>(values_.size()), values_.data(), final_attr_names, record);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to make record. rc=%s", strrc(rc));
        return rc;
      }
      rc = trx->insert_record(base_table, record,values_);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to insert record by transaction. rc=%s", strrc(rc));
      }
      return rc;

    } else {

      set<string> basetable_name_set;
      vector<string> base_attr_names;
      for(const string& attr_name:attr_names_) {
        string base_table_name = view->find_base_table_name(attr_name);
        if(base_table_name.empty()) {
          LOG_WARN("cannot find base table for view attribute %s", attr_name.c_str());
          return RC::INVALID_ARGUMENT;
        }
        basetable_name_set.insert(base_table_name);
        string base_field_name = view->find_base_table_field_name(attr_name);
        if(base_field_name.empty()) {
          LOG_WARN("cannot find base field for view attribute %s", attr_name.c_str());
          return RC::INVALID_ARGUMENT;
        }
        base_attr_names.push_back(base_field_name);
      
      }
      if(basetable_name_set.size()!=1) {
        LOG_WARN("cannot insert into view with multiple base tables");
        return RC::INVALID_ARGUMENT;
      }
      string base_table_name = *basetable_name_set.begin();
      Table* base_table = view->get_base_table(base_table_name);
      if(base_table==nullptr) {
        LOG_WARN("cannot find base table %s", base_table_name.c_str());
        return RC::INVALID_ARGUMENT;
      }

      rc = base_table->make_record(static_cast<int>(values_.size()), values_.data(), base_attr_names, record);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to make record. rc=%s", strrc(rc));
        return rc;
      }
      rc = trx->insert_record(base_table, record, values_);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to insert record by transaction. rc=%s", strrc(rc));
      }
      return rc;

    }



  } else {
      for(Value& value:values_) {
      if(value.length()>65535){
        LOG_WARN("value length exceeds limit: %d", value.length());
        return RC::INVALID_ARGUMENT;
      }
    }
    if(attr_names_.empty()) {
      rc = table_->make_record(static_cast<int>(values_.size()), values_.data(), record);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to make record. rc=%s", strrc(rc));
        return rc;
      }
    } else {
      rc = table_->make_record(static_cast<int>(values_.size()), values_.data(), attr_names_, record);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to make record. rc=%s", strrc(rc));
        return rc;
      }
    }
    

    rc = trx->insert_record(table_, record,values_);
    if (rc != RC::SUCCESS) {
      LOG_WARN("failed to insert record by transaction. rc=%s", strrc(rc));
    }
  }

  return rc;
}

RC InsertPhysicalOperator::next() { return RC::RECORD_EOF; }

RC InsertPhysicalOperator::close() { return RC::SUCCESS; }
