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
// Created by Wangyunlai on 2023/6/13.
//

#pragma once

#include "common/sys/rc.h"
#include "storage/common/meta_util.h"

class SQLStageEvent;

/**
 * @brief 创建表的执行器
 * @ingroup Executor
 */
class AlterTableExecutor
{
public:
  AlterTableExecutor()          = default;
  virtual ~AlterTableExecutor() = default;

  RC execute(SQLStageEvent *sql_event);

private:
    RC handle_rename_table(SQLStageEvent *sql_event);
    RC handle_add_column(SQLStageEvent *sql_event);
    RC handle_drop_column(SQLStageEvent *sql_event);
    RC handle_change_column(SQLStageEvent *sql_event);
    RC rename_table(SQLStageEvent *sql_event,string old_table_name, string new_table_name);
    RC handle_add_fulltext_index(SQLStageEvent *sql_event);
};
