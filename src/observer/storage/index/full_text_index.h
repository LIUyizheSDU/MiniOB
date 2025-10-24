/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#pragma once

#include "storage/index/index.h"
#include "storage/tokenizer/tokenizer.h"
#include "json/json.h"
#include "storage/table/table.h"
/**
 * @brief fulltext 全文索引
 * @ingroup Index
 */
class FullTextIndex : public Index
{
public:
  FullTextIndex(){};
  virtual ~FullTextIndex() noexcept {write_to_file();};

  RC create(Table *table, const char *file_name, const IndexMeta &index_meta, const vector<const FieldMeta *> &field_meta) override;
  RC open(Table *table, const char *file_name, const IndexMeta &index_meta, const vector<const FieldMeta *> &field_meta) override ;

  vector<RID> ann_search(const std::string &base_text, size_t limit) { return vector<RID>(); }

  //RC close();

  RC insert_entry(const char *record, const RID *rid, vector<Value> &values) override ;
  RC delete_entry(const char *record, const RID *rid, vector<Value> &values) override ;

  RC sync() override ;

  RC write_to_file();
  RC read_from_file();
  RC calc_bm25_score(const std::string &text,  std::string &query, double &score);
  IndexScanner * create_scanner(const char *left_key, int left_len, bool left_inclusive, const char *right_key,
      int right_len, bool right_inclusive,int comp_num, vector<Value> &left_values, vector<Value> &right_values) override {
        ASSERT(false, "FullTextIndex does not support create_scanner");
        return nullptr;
      }
private:
  bool                       inited_ = false;
  Table                     *table_  = nullptr;
  Tokenizer*                 tokenizer_ = nullptr;
  Json::Value                root;
  string                    path;
};
