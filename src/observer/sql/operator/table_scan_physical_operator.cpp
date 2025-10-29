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

#include "sql/operator/table_scan_physical_operator.h"
#include "event/sql_debug.h"
#include "storage/table/table.h"
#include "storage/table/view.h"


using namespace std;

RC TableScanPhysicalOperator::open(Trx *trx)
{
  if(table_->is_view()) {
    View* view = static_cast<View*>(table_);
    RecordPhysicalOperatorScanner *scanner = nullptr;
    RC rc = view->get_record_scanner(scanner, trx, mode_);
    if (rc != RC::SUCCESS) {
      LOG_WARN("failed to get view record scanner. rc=%s", strrc(rc));
      return rc;
    }
    record_scanner_ = scanner;
    tuple_.set_schema(view, view->table_meta().field_metas(),table_alias_);
    trx_ = trx;
    return rc;
  }
  // else
  RC rc = table_->get_record_scanner(record_scanner_, trx, mode_);
  if (rc == RC::SUCCESS) {
    tuple_.set_schema(table_, table_->table_meta().field_metas(),table_alias_);
  }
  trx_ = trx;
  return rc;
}

RC TableScanPhysicalOperator::next()
{
  RC rc = RC::SUCCESS;

  if(table_->is_view()) {
    bool filter_result = false;
    View* view = static_cast<View*>(table_);
    auto op_scanner = static_cast<RecordPhysicalOperatorScanner*>(record_scanner_);
    while (OB_SUCC(rc = op_scanner->next_tuple())) {
      LOG_TRACE("got a record. rid=%s", current_record_.rid().to_string().c_str());
      Tuple* tuple = op_scanner->current_tuple();
      int cell_num = tuple->cell_num();
      vector<Value> cells;
      for (int i = 0; i < cell_num; i++) {
        Value cell;
        rc = tuple->cell_at(i, cell);
        if (OB_FAIL(rc)) {
          LOG_WARN("failed to get cell at %d. rc=%s", i, strrc(rc));
          return rc;
        }
        sql_debug("get a tuple cell: %s", cell.to_string().c_str());
        cells.push_back(cell);
      }
      rc = view->make_record(cell_num, cells.data(), current_record_);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to make record for view. rc=%s", strrc(rc));
        return rc;
      }
    //  current_record_.set_rids(op_scanner->current_tuple()->rids());
      tuple_.set_record(&current_record_);
      tuple_.set_rids(tuple->rids());
      rc = filter(tuple_, filter_result);
      if (rc != RC::SUCCESS) {
        LOG_TRACE("record filtered failed=%s", strrc(rc));
        return rc;
      }

      if (filter_result) {
        sql_debug("get a tuple: %s", tuple_.to_string().c_str());
        break;
      } else {
        sql_debug("a tuple is filtered: %s", tuple_.to_string().c_str());
      }
    }
    return rc;
  }
  // else
  bool filter_result = false;
  while (OB_SUCC(rc = record_scanner_->next(current_record_))) {
    LOG_TRACE("got a record. rid=%s", current_record_.rid().to_string().c_str());
    
    tuple_.set_record(&current_record_);
    tuple_.set_rid(current_record_.rid());
    rc = filter(tuple_, filter_result);
    if (rc != RC::SUCCESS) {
      LOG_TRACE("record filtered failed=%s", strrc(rc));
      return rc;
    }

    if (filter_result) {
      sql_debug("get a tuple: %s", tuple_.to_string().c_str());
      break;
    } else {
      sql_debug("a tuple is filtered: %s", tuple_.to_string().c_str());
    }
  }
  return rc;
}

RC TableScanPhysicalOperator::close() {
  RC rc = RC::SUCCESS;
  if (record_scanner_ != nullptr) {
    rc = record_scanner_->close_scan();
    if (rc != RC::SUCCESS) {
      LOG_WARN("failed to close record scanner");
    }
    delete record_scanner_;
    record_scanner_ = nullptr;
  }
  return rc;

}

Tuple *TableScanPhysicalOperator::current_tuple()
{
  tuple_.set_record(&current_record_);
  return &tuple_;
}

string TableScanPhysicalOperator::param() const { return table_->name(); }

void TableScanPhysicalOperator::set_predicates(vector<unique_ptr<Expression>> &&exprs)
{
  predicates_ = std::move(exprs);
}

RC TableScanPhysicalOperator::filter(RowTuple &tuple, bool &result)
{
  RC    rc = RC::SUCCESS;
  Value value;
  for (unique_ptr<Expression> &expr : predicates_) {
    Tuple* final_tuple = &tuple;
    Tuple* joined_tuple = nullptr;
    if(outer_tuple_) {
      final_tuple = new JoinedTuple();
      joined_tuple = final_tuple;
      static_cast<JoinedTuple *>(final_tuple)->set_right(&tuple);
      static_cast<JoinedTuple *>(final_tuple)->set_left(const_cast<Tuple *>(outer_tuple_));
    }
    rc = expr->get_value(*final_tuple, value);

    if(joined_tuple)
    {
      delete joined_tuple;
      joined_tuple=nullptr;
    }
    if (rc != RC::SUCCESS) {
      return rc;
    }

    bool tmp_result = value.get_boolean();
    if (!tmp_result) {
      result = false;
      return rc;
    }
  }

  result = true;
  return rc;
}
