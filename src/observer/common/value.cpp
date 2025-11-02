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
// Created by WangYunlai on 2023/06/28.
//
#include <vector>
#include <sstream>
#include <limits>
#include "common/value.h"
#include "common/lang/comparator.h"
#include "common/lang/exception.h"
#include "common/lang/sstream.h"
#include "common/lang/string.h"
#include "common/log/log.h"
#include "common/type/date_type.h"

extern bool check_date_format(const string &data);
int date_to_int(const string &data)
{
  //printf("date_to_int: %s\n", data.c_str());
  
  // int year  = stoi(data.substr(0, 4));
  // int month = stoi(data.substr(5, 2));
  // int day   = stoi(data.substr(8, 2));
  // return year * 10000 + month * 100 + day;
  //考虑没有前导0的情况
  int year,month,day;
  sscanf(data.c_str(), "%d-%d-%d", &year, &month, &day);
  return year * 10000 + month * 100 + day;
}
Value::Value(int val) { set_int(val); }

Value::Value(float val) { set_float(val); }

Value::Value(bool val) { set_boolean(val); }


Value::Value(const char *s, int len /*= 0*/) { set_string(s, len); }

Value::Value(const Value &other)
{
  this->attr_type_ = other.attr_type_;
  this->length_    = other.length_;
  this->own_data_  = other.own_data_;
  switch (this->attr_type_) {
    case AttrType::CHARS: {
      set_string_from_other(other);
    } break;
    case AttrType::VECTORS: {
      const VectorData &src = other.value_.vector_value_;
      float *buf = nullptr;
      if (own_data_ && src.vector && src.dim) {
        buf = new float[src.dim];
        memcpy(buf, src.vector, sizeof(float)*src.dim);
      }
      value_.vector_value_ = VectorData{src.offset, src.dim, buf};
    } break;
    default: {
      this->value_ = other.value_;
    } break;
  }
}

Value::Value(Value &&other)
{
  this->attr_type_ = other.attr_type_;
  this->length_    = other.length_;
  this->own_data_  = other.own_data_;
  this->value_     = other.value_;
  other.own_data_  = false;
  other.value_.vector_value_.vector = nullptr;
  other.length_    = 0;
}

Value &Value::operator=(const Value &other)
{
  if (this == &other) {
    return *this;
  }
  reset();
  this->attr_type_ = other.attr_type_;
  this->length_    = other.length_;
  this->own_data_  = other.own_data_;
  switch (this->attr_type_) {
    case AttrType::CHARS: {
      set_string_from_other(other);
    } break;
    case AttrType::VECTORS: {
      this->set_vector(other.get_vector(), false);
      // this->own_data_ = true;////////////////////////////////////////
    }
    default: {
      this->value_ = other.value_;
    } break;
  }
  return *this;
}

Value &Value::operator=(Value &&other)
{
  if (this == &other) {
    return *this;
  }
  reset();
  this->attr_type_ = other.attr_type_;
  this->length_    = other.length_;
  this->own_data_  = other.own_data_;
  this->value_     = other.value_;
  other.own_data_  = false;
  other.value_.vector_value_.vector = nullptr;
  other.length_    = 0;
  return *this;
}

void Value::reset()
{
  switch (attr_type_) {
    case AttrType::CHARS:
      if (own_data_ && value_.pointer_value_ != nullptr) {
        delete[] value_.pointer_value_;
        value_.pointer_value_ = nullptr;
      }
      break;
    case AttrType::VECTORS:
      delete_vector_if_own(*this);
      break;
    default: break;
  }

  attr_type_ = AttrType::UNDEFINED;
  length_    = 0;
  own_data_  = false;
}

void Value::set_data(char *data, int length)
{
  switch (attr_type_) {
    case AttrType::CHARS: {
      set_string(data, length);
    } break;
    case AttrType::INTS: {
      value_.int_value_ = *(int *)data;
      length_           = length;
    } break;
    case AttrType::FLOATS: {
      value_.float_value_ = *(float *)data;
      length_             = length;
    } break;
    case AttrType::BOOLEANS: {
      value_.bool_value_ = *(int *)data != 0;
      length_            = length;
    } break;
    case AttrType::DATES: {
      value_.int_value_ = *(int *)data;
      length_           = length;
    } break;
    

    default: {
      LOG_WARN("unknown data type: %d", attr_type_);
    } break;
  }
}

void Value::set_int(int val)
{
  reset();
  attr_type_        = AttrType::INTS;
  value_.int_value_ = val;
  length_           = sizeof(val);
}

void Value::set_float(float val)
{
  reset();
  attr_type_          = AttrType::FLOATS;
  value_.float_value_ = val;
  length_             = sizeof(val);
}
void Value::set_boolean(bool val)
{
  reset();
  attr_type_         = AttrType::BOOLEANS;
  value_.bool_value_ = val;
  length_            = sizeof(val);
}

void Value::set_string(const char *s, int len /*= 0*/)
{
  reset();
  string tmp(s);
  if(check_date_format(tmp))
  {
    attr_type_ = AttrType::DATES;
    value_.int_value_ = date_to_int(tmp);
    length_           = sizeof(value_.int_value_);
    return;
  }
  attr_type_ = AttrType::CHARS;
  if (s == nullptr) {
    value_.pointer_value_ = nullptr;
    length_               = 0;
  } else {
    own_data_ = true;
    if (len > 0) {
      len = strnlen(s, len);
    } else {
      len = strlen(s);
    }
    value_.pointer_value_ = new char[len + 1];
    length_               = len;
    memcpy(value_.pointer_value_, s, len);
    value_.pointer_value_[len] = '\0';
  }
}
void Value::set_date(int val)
{
  reset();
  attr_type_        = AttrType::DATES;
  value_.int_value_ = val;
  length_           = sizeof(val);
}
void Value::set_text(const char *s, int len, bool give_ownership)
{
  attr_type_ = AttrType::TEXTS;
  if (s == nullptr) {
    length_ = 0;
  } else {
    length_                = len;
    value_.text_value_.len = len;
    own_data_              = true;
    if (!give_ownership) {
      auto buffer = new char[len + 1];
      memcpy(buffer, s, len);
      buffer[len]            = '\0';
      value_.text_value_.str = buffer;
    } else {
      value_.text_value_.str = s;
    }
  }
}
void Value::set_value(const Value &value)
{
  switch (value.attr_type_) {
    case AttrType::INTS: {
      set_int(value.get_int());
    } break;
    case AttrType::FLOATS: {
      set_float(value.get_float());
    } break;
    case AttrType::CHARS: {
      set_string(value.get_string().c_str());
    } break;
    case AttrType::BOOLEANS: {
      set_boolean(value.get_boolean());
    } break;
    case AttrType::DATES: {
      set_int(value.get_int());
      this->attr_type_ = AttrType::DATES;
    } break;
    case AttrType::NULLS: {
      set_null();
    } break;
    default: {
      ASSERT(false, "got an invalid value type");
    } break;
  }
}

void Value::set_string_from_other(const Value &other)
{
  ASSERT(attr_type_ == AttrType::CHARS, "attr type is not CHARS");
  if (own_data_ && other.value_.pointer_value_ != nullptr && length_ != 0) {
    this->value_.pointer_value_ = new char[this->length_ + 1];
    memcpy(this->value_.pointer_value_, other.value_.pointer_value_, this->length_);
    this->value_.pointer_value_[this->length_] = '\0';
  }
}

const char *Value::data() const
{
  switch (attr_type_) {
    case AttrType::CHARS: {
      return value_.pointer_value_;
    } break;
    default: {
      return (const char *)&value_;
    } break;
  }
}

string Value::to_string() const
{
  string res;
  RC     rc = DataType::type_instance(this->attr_type_)->to_string(*this, res);
  if (OB_FAIL(rc)) {
    LOG_WARN("failed to convert value to string. type=%s", attr_type_to_string(this->attr_type_));
    return "";
  }
  return res;
}

int Value::compare(const Value &other) const { return DataType::type_instance(this->attr_type_)->compare(*this, other); }

int Value::get_int() const
{
  switch (attr_type_) {
    case AttrType::CHARS: {
      try {
        return (int)(stol(value_.pointer_value_));
      } catch (exception const &ex) {
        LOG_TRACE("failed to convert string to number. s=%s, ex=%s", value_.pointer_value_, ex.what());
        return 0;
      }
    }
    case AttrType::INTS: {
      return value_.int_value_;
    }
    case AttrType::FLOATS: {
      return (int)(value_.float_value_);
    }
    case AttrType::BOOLEANS: {
      return (int)(value_.bool_value_);
    }
    case AttrType::DATES: {
      return (int)value_.int_value_;
    }
    default: {
      LOG_WARN("unknown data type. type=%d", attr_type_);
      return 0;
    }
  }
  return 0;
}

float Value::get_float() const
{
  switch (attr_type_) {
    case AttrType::CHARS: {
      try {
        return stof(value_.pointer_value_);
      } catch (exception const &ex) {
        LOG_TRACE("failed to convert string to float. s=%s, ex=%s", value_.pointer_value_, ex.what());
        return 0.0;
      }
    } break;
    case AttrType::INTS: {
      return float(value_.int_value_);
    } break;
    case AttrType::FLOATS: {
      return value_.float_value_;
    } break;
    case AttrType::BOOLEANS: {
      return float(value_.bool_value_);
    } break;
    case AttrType::DATES: {
      return float(value_.int_value_) ; 
    } break;
    default: {
      LOG_WARN("unknown data type. type=%d", attr_type_);
      return 0;
    }
  }
  return 0;
}

string Value::get_string() const { return this->to_string(); }

bool Value::get_boolean() const
{
  switch (attr_type_) {
    case AttrType::CHARS: {
      try {
        float val = stof(value_.pointer_value_);
        if (val >= EPSILON || val <= -EPSILON) {
          return true;
        }

        int int_val = stol(value_.pointer_value_);
        if (int_val != 0) {
          return true;
        }

        return value_.pointer_value_ != nullptr;
      } catch (exception const &ex) {
        LOG_TRACE("failed to convert string to float or integer. s=%s, ex=%s", value_.pointer_value_, ex.what());
        return value_.pointer_value_ != nullptr;
      }
    } break;
    case AttrType::INTS: {
      return value_.int_value_ != 0;
    } break;
    case AttrType::FLOATS: {
      float val = value_.float_value_;
      return val >= EPSILON || val <= -EPSILON;
    } break;
    case AttrType::BOOLEANS: {
      return value_.bool_value_;
    } break;
    case AttrType::DATES: {
      return value_.int_value_ != 0;
    } break;
    default: {
      LOG_WARN("unknown data type. type=%d", attr_type_);
      return false;
    }
  }
  return false;
}

VectorData Value::get_vector() const
{
  if (attr_type_ != AttrType::VECTORS) {
    LOG_WARN("try to get vector from non-vector value, type=%d", static_cast<int>(attr_type_));
    return VectorData{0, 0, nullptr};
  }
  return value_.vector_value_;
}

/* ----------------  vector  ---------------- */
void Value::delete_vector_if_own(Value &v)
{
  if (v.attr_type_ == AttrType::VECTORS && v.own_data_ &&
      v.value_.vector_value_.vector != nullptr) {
    delete[] v.value_.vector_value_.vector;
    v.value_.vector_value_.vector = nullptr;
  }
}

void Value::set_vector(const VectorData &vec, bool own)
{
  reset();                       // 先把自己清掉，防止旧内存泄漏
  attr_type_               = AttrType::VECTORS;
  length_                  = VectorData::field_size;
  own_data_                = true;
  value_.vector_value_.dim   = vec.dim;
  value_.vector_value_.offset= vec.offset;
  if(own) {
    value_.vector_value_.vector= vec.vector;
    const_cast<VectorData&>(vec).vector = nullptr; // 转移所有权
  } else if (vec.vector != nullptr && vec.dim > 0) {
    value_.vector_value_.vector=new float[vec.dim];
    memcpy((void*)value_.vector_value_.vector, vec.vector, sizeof(float)*vec.dim);
  }
  
}

void Value::set_vector(const char *json)
{
    reset();
    if (!json || *json != '[') {
        set_null();
        return;
    }

    std::vector<float> tmp;
    const char *p = json + 1;          // 跳过 '['
    while (1) {
        char *end = nullptr;
        float v = std::strtof(p, &end);

        /* 关键：strtof 失败时 end == p */
        if (end == p) {
            set_null();
            return;
        }

        tmp.push_back(v);
        p = end;

        /* 跳过空白 */
        while (*p==' ' || *p=='\t' || *p=='\n' || *p=='\r') ++p;

        if (*p == ']') break;        // 正常结束
        if (*p != ',') {               // 非法字符
            set_null();
            return;
        }
        ++p;                           // 跳过 ','
    }

    if (tmp.empty()) {
        set_null();
        return;
    }

    float *buf = new float[tmp.size()];
    memcpy(buf, tmp.data(), sizeof(float) * tmp.size());

    attr_type_                 = AttrType::VECTORS;
    length_                    = VectorData::field_size;
    own_data_                  = true;
    value_.vector_value_.dim   = tmp.size();
    value_.vector_value_.offset= 0;
    value_.vector_value_.vector= buf;
}