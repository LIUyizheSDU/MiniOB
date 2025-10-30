/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "storage/tokenizer/jieba_tokenizer.h"
#include "common/utils/private_accessor.h"
#include "unordered_set"
// #include "memtracer/mt_info.h"
#include "common/sys/rc.h"
IMPLEMENT_GET_PRIVATE_VAR(KeywordExtractor, cppjieba::KeywordExtractor, stopWords_, std::unordered_set<std::string>)

JiebaTokenizer* JiebaTokenizer::get_instance_ptr()
{
  // int32_t mem_before = memtracer::allocated_memory();
  // printf("Memory before init: %u bytes", mem_before);
  static JiebaTokenizer instance;
  // int32_t mem_after = memtracer::allocated_memory();
  // printf("Memory after init: %u bytes", mem_after);
  // exit(-2); //this is test for fisrt execute
  return &instance;
}

RC JiebaTokenizer::cut(std::string &text, std::vector<std::string> &tokens)
{
    // Implement Jieba tokenizer logic here
    jieba.Cut(text, tokens);
    // Remove stop words
    if(stops.empty()) {
      auto &stopWords_ = *GET_PRIVATE(cppjieba::KeywordExtractor, &jieba.extractor, KeywordExtractor, stopWords_);
      for(auto it = stopWords_.begin(); it != stopWords_.end(); ++it) {
        std::string tmp = *it;
        if(tmp.back()!='\r'){
          stops = stopWords_;
          break;
        }
        tmp.pop_back();
        stops.insert(tmp);
      }
    }
    auto stopwords = stops;
    tokens.erase(std::remove_if(tokens.begin(),
                        tokens.end(),
                        [&stopwords](const std::string &word) { return stopwords.find(word) != stopwords.end(); }),
        tokens.end());
    return RC::SUCCESS;
}