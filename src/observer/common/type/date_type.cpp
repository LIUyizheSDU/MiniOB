/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "common/lang/comparator.h"
#include "common/lang/sstream.h"
#include "common/log/log.h"
#include "common/type/date_type.h"
#include "common/value.h"
bool check_date_format(const string &data)
{
  // data like xxxx-xx-xx
  // date测试可能超过2038年2月，也可能小于1970年1月1号。注意处理非法的date输入（考虑date
  // 类型的值的合法性，如考虑闰年的情况）
  if (data.length() != 10 || data[4] != '-' || data[7] != '-') {
    return false;
  }
  for (int i = 0; i < 10; ++i) {
    if (i == 4 || i == 7) {
      continue;
    }
    if (data[i] < '0' || data[i] > '9') {
      return false;
    }
  }
  // 这里可以添加更多的日期格式验证逻辑，比如检查月份和日期的有效性
  // 例如，月份应该在1到12之间，日期应该在1到31之间，考虑闰年等情况
  int year  = stoi(data.substr(0, 4));
  int month = stoi(data.substr(5, 2));
  int day   = stoi(data.substr(8, 2));
  if (month < 1 || month > 12 || day < 1 || day > 31) {
    return false;
  }
  if (month == 2) {
    // 检查闰年
    if ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0)) {
      // 闰年，2月有29天
      if (day > 29) {
        return false;
      }
    } else {
      // 平年，2月有28天
      if (day > 28) {
        return false;
      }
    }
  } else if ((month == 4 || month == 6 || month == 9 || month == 11) && day > 30) {
    // 4月、6月、9月、11月只有30天
    return false;
  }
  // 如果所有检查都通过，则认为日期格式正确
  return true;
}

int DateType::compare(const Value &left, const Value &right) const
{
  ASSERT(left.attr_type() == AttrType::DATES, "left type is not date");
  ASSERT(right.attr_type() == AttrType::DATES, "right type is not date");
  return common::compare_int((void *)&left.value_.int_value_, (void *)&right.value_.int_value_);
}
RC DateType::add(const Value &left, const Value &right, Value &result) const
{

  //   if (right.attr_type() == AttrType::INTS) {
  //     return common::compare_int((void *)&left.value_.int_value_, (void *)&right.value_.int_value_);
  //   } else if (right.attr_type() == AttrType::FLOATS) {
  //     float left_val  = left.get_float();
  //     float right_val = right.get_float();
  //     return common::compare_float((void *)&left_val, (void *)&right_val);
  //   }
  return RC::UNSUPPORTED;
}

RC DateType::cast_to(const Value &val, AttrType type, Value &result) const
{
  //   switch (type) {
  //     case AttrType::FLOATS: {
  //       float float_value = val.get_int();
  //       result.set_float(float_value);
  //       return RC::SUCCESS;
  //     }
  //     default: LOG_WARN("unsupported type %d", type); return RC::SCHEMA_FIELD_TYPE_MISMATCH;
  //   }
  return RC::UNSUPPORTED;
}

RC DateType::subtract(const Value &left, const Value &right, Value &result) const { return RC::UNSUPPORTED; }

RC DateType::multiply(const Value &left, const Value &right, Value &result) const { return RC::UNSUPPORTED; }

RC   DateType::negative(const Value &val, Value &result) const { return RC::UNSUPPORTED; }

RC DateType::set_value_from_str(Value &val, const string &data) const
{
  RC  rc = RC::SUCCESS;
    if (!check_date_format(data)) {
        LOG_WARN("invalid date format: %s", data.c_str());
        return RC::SCHEMA_FIELD_TYPE_MISMATCH;
    }
 
  val.set_date(data.c_str(), data.length());

  return rc;
}

RC DateType::to_string(const Value &val, string &result) const
{
  stringstream ss;
  ss << val.value_.int_value_/10000 << "-" << (val.value_.int_value_/100)%100 << "-" << val.value_.int_value_%100;
  result = ss.str();
  return RC::SUCCESS;
}