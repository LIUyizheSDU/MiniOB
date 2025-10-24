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
#include "cppjieba/Jieba.hpp"
#include "common/sys/rc.h"
#include "storage/tokenizer/tokenizer.h"

class JiebaTokenizer : public Tokenizer
{
public:
  // 删除拷贝构造函数和赋值操作符
  JiebaTokenizer(const JiebaTokenizer&) = delete;
  JiebaTokenizer& operator=(const JiebaTokenizer&) = delete;
  
  // 获取单例实例的静态方法
  static JiebaTokenizer* get_instance_ptr()
  {
    static JiebaTokenizer instance;
    return &instance;
  }
  
  RC cut(std::string &text, std::vector<std::string> &tokens) override;

private:
  // 私有构造函数
  JiebaTokenizer() 
  {

  }
  
  ~JiebaTokenizer() override = default;

private:
  cppjieba::Jieba jieba;
  std::unordered_set<std::string> stops;
};