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

#include "sql/operator/delete_physical_operator.h"
#include "common/log/log.h"
#include "storage/table/table.h"
#include "storage/trx/trx.h"
#include "storage/table/view.h"

RC DeletePhysicalOperator::open(Trx *trx)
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

  // while (OB_SUCC(rc = child->next())) {
  //   Tuple *tuple = child->current_tuple();
  //   if (nullptr == tuple) {
  //     LOG_WARN("failed to get current record: %s", strrc(rc));
  //     return rc;
  //   }

  //   RowTuple *row_tuple = static_cast<RowTuple *>(tuple);
  //   Record   &record    = row_tuple->record();
  //   records_.emplace_back(std::move(record));
  // }

  // child->close();



  if(table_->is_view()) {
    View* view = static_cast<View*>(table_);
    if(view->has_aggregate()) {
      LOG_WARN("cannot delete from view with aggregate functions");
      return RC::INVALID_ARGUMENT;
    }
    if(view->base_tables().size()!=1) {
      LOG_WARN("cannot delete from view with multiple base tables");
      return RC::INVALID_ARGUMENT;
    }
    Table* base_table = view->base_tables()[0];


    unordered_set<RID, RIDHash> base_rids;
     while (OB_SUCC(rc = child->next())) {
      Tuple *tuple = child->current_tuple();
      if (nullptr == tuple) {
        LOG_WARN("failed to get current record: %s", strrc(rc));
        return rc;
      }

      RowTuple *row_tuple = static_cast<RowTuple *>(tuple);
      //Record   &record    = row_tuple->record();
      vector<RID> rids = row_tuple->rids();
      ASSERT(rids.size()==1, "rids size should be 1");

      base_rids.insert(rids[0]);
      //record.set_rid(rids[0]);
      //records_.emplace_back(std::move(record));
    }
    for(auto it = base_rids.begin(); it!=base_rids.end(); ++it) {
      Record record;
      rc = base_table->get_record(*it, record);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to get record from base table: %s", strrc(rc));
        return rc;
      }
      vector<Value> values;
      rc = trx_->delete_record(base_table, record, values);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to delete record: %s", strrc(rc));
        return rc;
      }
    }
    child->close();
    

  } else {
      // 先收集记录再删除
      // 记录的有效性由事务来保证，如果事务不保证删除的有效性，那说明此事务类型不支持并发控制，比如VacuousTrx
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
      for (Record &record : records_) {
        vector<Value> values;
        rc = trx_->delete_record(table_, record, values);
        if (rc != RC::SUCCESS) {
          LOG_WARN("failed to delete record: %s", strrc(rc));
          return rc;
        }
      }
  }


  return RC::SUCCESS;
}

RC DeletePhysicalOperator::next()
{
  return RC::RECORD_EOF;
}

RC DeletePhysicalOperator::close()
{
  return RC::SUCCESS;
}
