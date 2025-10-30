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
#include "common/log/log.h"
#include "common/type/char_type.h"
#include "common/value.h"

int CharType::compare(const Value &left, const Value &right) const
{
  if(right.attr_type() == AttrType::NULLS) {
    return left.attr_type() == AttrType::NULLS ? 0 : 1; // NULL < any non-NULL
  }
  if(left.attr_type() == AttrType::CHARS && right.attr_type() == AttrType::CHARS) {
      return common::compare_string(
          (void *)left.value_.pointer_value_, left.length_, (void *)right.value_.pointer_value_, right.length_);
  }
  if(left.attr_type() == AttrType::CHARS && right.attr_type() == AttrType::INTS) {
      int tmp = left.get_int();
      return common::compare_int((void *)(&tmp), (void *)(&right.value_.int_value_));
  }
  if(left.attr_type() == AttrType::CHARS && right.attr_type() == AttrType::FLOATS) {
      float tmp = left.get_float();
      return common::compare_float((void *)(&tmp), (void *)(&right.value_.float_value_));
  }
  return INT32_MAX; // 未实现的比较
}



RC CharType::set_value_from_str(Value &val, const string &data) const
{
  val.set_string(data.c_str());
  return RC::SUCCESS;
}

RC CharType::cast_to(const Value &val, AttrType type, Value &result) const
{
   switch (type) {
    // case AttrType::INTS: {
    //   int to = int(common::db_str_to_float(val.value_.pointer_value_));
    //   result.set_int(to);
    //   break;
    // }
    // case AttrType::FLOATS: {
    //   float to = common::db_str_to_float(val.value_.pointer_value_);
    //   result.set_float(to);
    //   break;
    // }
    case AttrType::VECTORS: {
      // 复用 Value 里已经写好的 JSON 解析
      Value tmp;
      tmp.set_vector(val.value_.pointer_value_);   // 会 new float[] 并接管
      result = std::move(tmp);                     // 把所有权交给 result
      return RC::SUCCESS;
    }
    case AttrType::TEXTS: {
      if (val.length() > 65535) {
        LOG_WARN("text field length %d is greater than max length 65535", val.length());
        return RC::UNSUPPORTED;
      }
      result.set_text(val.value_.pointer_value_, val.length());
      return RC::SUCCESS;
    }
    default: return RC::UNIMPLEMENTED;
  }
  return RC::SUCCESS;
}

int CharType::cast_cost(AttrType type)
{
  if (type == AttrType::CHARS) {
    return 0;
  }
  return INT32_MAX;
}

RC CharType::to_string(const Value &val, string &result) const
{
  stringstream ss;
  ss << val.value_.pointer_value_;
  result = ss.str();
  return RC::SUCCESS;
}