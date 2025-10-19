// /* Copyright (c) 2021 Xie Meiyi(xiemeiyi@hust.edu.cn) and OceanBase and/or its affiliates. All rights reserved.
// miniob is licensed under Mulan PSL v2.
// You can use this software according to the terms and conditions of the Mulan PSL v2.
// You may obtain a copy of Mulan PSL v2 at:
//          http://license.coscl.org.cn/MulanPSL2
// THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
// EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
// MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
// See the Mulan PSL v2 for more details. */

// //
// // Created by Meiyi & Wangyunlai on 2021/5/12.
// //

// #pragma once

// #include "common/types.h"
// #include "common/lang/span.h"
// #include "common/lang/functional.h"
// #include <string>
// #include "common/sys/rc.h"
// #include "sql/parser/parse_defs.h"
// #include "sql/stmt/stmt.h"
// #include "sql/stmt/select_stmt.h"
// class Db;

// /**
//  * @brief 视图
//  *
//  */
// class View : public Table
// {
// public:
//   View() = default;
//   ~View();
//   RC create(Db *db,  const char *path, const char *name, const char *base_dir,std::string sql);
//   RC open(Db *db, const char *name, const char *base_dir);
//   RC get_stmt(std::unique_ptr<SelectStmt> &stmt);

//   const char *name() const;
//   Db *db() const { return db_; }


// private:
//   bool check_can_update();
//   RC  check_valid();

// private:
//   Db       *db_ = nullptr;
//   std::string   sql_str_;
//   std::string   name_;
//   bool can_update_ = false;
  
// //  std::unique_ptr<SelectStmt> stmt_ = nullptr;
// };
