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
// Created by Wangyunlai.wyl on 2021/5/18.
//

#include "storage/index/index_meta.h"
#include "common/lang/string.h"
#include "common/log/log.h"
#include "storage/field/field_meta.h"
#include "storage/table/table_meta.h"
#include "json/json.h"

const static Json::StaticString FIELD_NAME("name");
const static Json::StaticString FIELD_FIELD_NAME("field_names");
const static Json::StaticString IS_UNIQUE("is_unique");
RC IndexMeta::init(const char *name, const vector<const FieldMeta *> &fields,bool is_unique)
{
  if (common::is_blank(name) || fields.empty()) {
    LOG_ERROR("Failed to init index, name is empty or fields is empty.");
    return RC::INVALID_ARGUMENT;
  }

  name_ = name;
  for (const FieldMeta *field : fields) {
    if (field == nullptr || common::is_blank(field->name())) {
      LOG_ERROR("Failed to init index, field is null or field name is empty.");
      return RC::INVALID_ARGUMENT;
    }
    fields_.push_back(field->name());
  }
  is_unique_ = is_unique;
  return RC::SUCCESS;
}


void IndexMeta::to_json(Json::Value &json_value) const
{
  json_value[FIELD_NAME]       = name_;
  json_value[FIELD_FIELD_NAME] = Json::Value(Json::arrayValue);
  for (const string &field_name : fields_) {
    json_value[FIELD_FIELD_NAME].append(field_name);
  }
  json_value[IS_UNIQUE] = is_unique_;

}

RC IndexMeta::from_json(const TableMeta &table, const Json::Value &json_value, IndexMeta &index)
{
  const Json::Value &name_value  = json_value[FIELD_NAME];
  const Json::Value &field_value = json_value[FIELD_FIELD_NAME];
  const Json::Value &is_unique = json_value[IS_UNIQUE];
  if (!name_value.isString()) {
    LOG_ERROR("Index name is not a string. json value=%s", name_value.toStyledString().c_str());
    return RC::INTERNAL;
  }
  vector<const FieldMeta *> fields;
  if (!field_value.isArray()) {
    LOG_ERROR("Field name of index [%s] is not a array. json value=%s",
        name_value.asCString(), field_value.toStyledString().c_str());
    return RC::INTERNAL;
  }
  for(const Json::Value &field_name : field_value) {
    if (!field_name.isString()) {
      LOG_ERROR("Field name of index [%s] is not a string. json value=%s",
          name_value.asCString(), field_name.toStyledString().c_str());
      return RC::INTERNAL;
    }
  }
  for (const Json::Value &field_name : field_value) {
    const FieldMeta *field = table.field(field_name.asCString());
    if (nullptr == field) {
      LOG_ERROR("Deserialize index [%s]: no such field: %s", name_value.asCString(), field_name.asCString());
      return RC::SCHEMA_FIELD_MISSING;
    }
    fields.push_back(field);
  }

  return index.init(name_value.asCString(), fields, is_unique.asBool());
}

const char *IndexMeta::name() const { return name_.c_str(); }

const vector<string>& IndexMeta::field_names() const { return fields_; }

void IndexMeta::desc(ostream &os) const { os << "index name=" << name_ << ", fields=" ;
  os << "[";
  for (size_t i = 0; i < fields_.size(); ++i) {
    os << fields_[i];
    if (i != fields_.size() - 1) {
      os << ", ";
    }
  }
  os << "]";
}