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

#include "sql/operator/select_func_physical_operator.h"
#include "common/log/log.h"
#include "storage/record/record.h"
#include "storage/table/table.h"

using namespace std;

FunctionPhysicalOperator::FunctionPhysicalOperator(vector<unique_ptr<Expression>> &&expressions)
  : expressions_(std::move(expressions)),tuple_(expressions_)
{

}

RC FunctionPhysicalOperator::open(Trx *trx)
{
  this->calced_ = false;
  return RC::SUCCESS;
}

RC FunctionPhysicalOperator::next()
{

  if (calced_) {
    return RC::RECORD_EOF;
  }
  this->calced_ = true;
  
  tuple_.set_tuple(nullptr);
  return RC::SUCCESS;
}

RC FunctionPhysicalOperator::close()
{
  return RC::SUCCESS;
}
Tuple *FunctionPhysicalOperator::current_tuple()
{
  return &tuple_;
}

RC FunctionPhysicalOperator::tuple_schema(TupleSchema &schema) const
{
  for (const unique_ptr<Expression> &expression : expressions_) {
    schema.append_cell(expression->name());
  }
  return RC::SUCCESS;
}