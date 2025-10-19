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
#include "common/type/integer_type.h"
#include "common/value.h"

int IntegerType::compare(const Value &left, const Value &right) const
{
  if(right.attr_type() == AttrType::NULLS) {
    return left.attr_type() == AttrType::NULLS ? 0 : 1; // NULL < any non-NULL
  }
  ASSERT(left.attr_type() == AttrType::INTS, "left type is not integer");
  ASSERT(right.attr_type() == AttrType::INTS || right.attr_type() == AttrType::FLOATS, "right type is not numeric");
  if (right.attr_type() == AttrType::INTS) {
    return common::compare_int((void *)&left.value_.int_value_, (void *)&right.value_.int_value_);
  } else if (right.attr_type() == AttrType::FLOATS) {
    float left_val  = left.get_float();
    float right_val = right.get_float();
    return common::compare_float((void *)&left_val, (void *)&right_val);
  }
  return INT32_MAX;
}

RC IntegerType::cast_to(const Value &val, AttrType type, Value &result) const
{
  switch (type) {
  case AttrType::FLOATS: {
    float float_value = val.get_int();
    result.set_float(float_value);
    return RC::SUCCESS;
  }
  case AttrType::INTS: {
    result.set_int(val.get_int());
    return RC::SUCCESS;
  }
  case AttrType::CHARS: {
    string str_value;
    RC rc = to_string(val, str_value);
    if (rc != RC::SUCCESS) {
      return rc;
    }
    result.set_string(str_value.c_str(), static_cast<int>(str_value.length()));
    return RC::SUCCESS;
  }
  default:
    LOG_WARN("unsupported type %d", type);
    return RC::SCHEMA_FIELD_TYPE_MISMATCH;
  }
}

RC IntegerType::add(const Value &left, const Value &right, Value &result) const
{
  if(right.attr_type() == AttrType::NULLS || left.attr_type() == AttrType::NULLS)
  {
    result.set_null();
    return RC::SUCCESS;
  }
  result.set_int(left.get_int() + right.get_int());
  return RC::SUCCESS;
}

RC IntegerType::subtract(const Value &left, const Value &right, Value &result) const
{
  if(right.attr_type() == AttrType::NULLS || left.attr_type() == AttrType::NULLS)
  {
    result.set_null();
    return RC::SUCCESS;
  }
  result.set_int(left.get_int() - right.get_int());
  return RC::SUCCESS;
}

RC IntegerType::multiply(const Value &left, const Value &right, Value &result) const
{
  if(right.attr_type() == AttrType::NULLS || left.attr_type() == AttrType::NULLS)
  {
    result.set_null();
    return RC::SUCCESS;
  }
  result.set_int(left.get_int() * right.get_int());
  return RC::SUCCESS;
}

RC IntegerType::negative(const Value &val, Value &result) const
{
  if(val.attr_type() == AttrType::NULLS)
  {
    result.set_null();
    return RC::SUCCESS;
  }
  result.set_int(-val.get_int());
  return RC::SUCCESS;
}

RC IntegerType::set_value_from_str(Value &val, const string &data) const
{
  RC                rc = RC::SUCCESS;
  stringstream deserialize_stream;
  deserialize_stream.clear();  // 清理stream的状态，防止多次解析出现异常
  deserialize_stream.str(data);
  int int_value;
  deserialize_stream >> int_value;
  if (!deserialize_stream || !deserialize_stream.eof()) {
    rc = RC::SCHEMA_FIELD_TYPE_MISMATCH;
  } else {
    val.set_int(int_value);
  }
  return rc;
}

RC IntegerType::to_string(const Value &val, string &result) const
{
  stringstream ss;
  ss << val.value_.int_value_;
  result = ss.str();
  return RC::SUCCESS;
}
RC IntegerType::MaxValue(Value &result) const
{
  // 设置 result 为一个非常大的整数值，例如 INT32_MAX
  result.set_int(INT32_MAX);
  result.set_type(AttrType::INTS);
  return RC::SUCCESS;
}
RC IntegerType::MinValue(Value &result) const
{
  // 设置 result 为一个非常小的整数值，例如 INT32_MIN
  result.set_int(INT32_MIN);
  result.set_type(AttrType::INTS);
  return RC::SUCCESS;
}