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

#include "sql/operator/union_physical_operator.h"
#include "common/log/log.h"
#include "storage/record/record.h"
#include "storage/table/table.h"

using namespace std;

UnionPhysicalOperator::UnionPhysicalOperator(vector<bool> is_all)
  : is_all_(std::move(is_all))
{
    now_child_index_ = 0;
    last_not_all_index_ = -2;
}

RC UnionPhysicalOperator::open(Trx *trx)
{
  if (children_.empty()) {
    return RC::SUCCESS;
  }
  now_child_index_ = 0;
  last_not_all_index_ = -2;
  RC rc = RC::SUCCESS;
  for(size_t i = 0; i < children_.size(); i++) {
    rc = children_[i]->open(trx);
    if (rc != RC::SUCCESS) {
      LOG_WARN("failed to open child operator: %s", strrc(rc));
      return rc;
    }
    // if (!is_all_[i]) {
    //   last_not_all_index_ = static_cast<int>(i);
    // }
  }
  for (int i = static_cast<int>(is_all_.size()) - 1; i >=0 ; i--) {
    if (!is_all_[i]) {
      last_not_all_index_ = i;
      break;
    }
  }
  if (rc != RC::SUCCESS) {
    LOG_WARN("failed to open child operator: %s", strrc(rc));
    return rc;
  }

  return RC::SUCCESS;
}

RC UnionPhysicalOperator::next()
{
    RC rc = RC::SUCCESS;
    while (now_child_index_ < static_cast<int>(children_.size())) {
        rc = children_[now_child_index_]->next();
        if (rc == RC::SUCCESS) {
          tuple_ = children_[now_child_index_]->current_tuple();
          if(now_child_index_<= last_not_all_index_+1) {
            if (hmap_.find(tuple_->to_string()) != hmap_.end()) {
              // 已经存在，继续读下一个
              continue;
            } else {
              // 不存在，加入hash表并返回该tuple
              hmap_.insert(tuple_->to_string());
            }
          } else {
            // all 直接返回
          }

          return rc;
        } else if (rc == RC::RECORD_EOF) {
            // 该子操作符读完，切换到下一个子操作符
            now_child_index_++;
            continue;
        } else {
            LOG_WARN("failed to get next tuple from child operator: %s", strrc(rc));
            return rc;
        }
    }
    return RC::RECORD_EOF;
}

RC UnionPhysicalOperator::close()
{
  for (auto &child : children_) {
    RC rc = child->close();
    if (rc != RC::SUCCESS) {
      LOG_WARN("failed to close child operator: %s", strrc(rc));
      return rc;
    }
  }
  now_child_index_ = 0;
  last_not_all_index_ = -2;
  hmap_.clear();
  return RC::SUCCESS;
}

Tuple *UnionPhysicalOperator::current_tuple()
{
  return tuple_;
}

RC UnionPhysicalOperator::tuple_schema(TupleSchema &schema) const
{
  return children_[0]->tuple_schema(schema);
}