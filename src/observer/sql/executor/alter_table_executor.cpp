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

#include "sql/executor/alter_table_executor.h"

#include "common/log/log.h"
#include "event/session_event.h"
#include "event/sql_event.h"
#include "session/session.h"
#include "sql/stmt/alter_table_stmt.h"
#include "storage/db/db.h"
#include "storage/trx/trx.h"
#include "storage/record/record_scanner.h"

RC AlterTableExecutor::execute(SQLStageEvent *sql_event)
{
  Stmt *stmt = sql_event->stmt();
  ASSERT(stmt->type() == StmtType::ALTER_TABLE,
      "create table executor can not run this command: %d",
      static_cast<int>(stmt->type()));

  AlterTableStmt *alter_table_stmt = static_cast<AlterTableStmt *>(stmt);

  //const char *table_name = alter_table_stmt->table_name().c_str();

  if (alter_table_stmt->alter_type() == RENAME_TABLE) {
    return handle_rename_table(sql_event);
  } else if (alter_table_stmt->alter_type() == ADD_COLUMN) {
    return handle_add_column(sql_event);
  } else if (alter_table_stmt->alter_type() == DROP_COLUMN) {
    return handle_drop_column(sql_event);
  } else if (alter_table_stmt->alter_type() == CHANGE_COLUMN) {
    return handle_change_column(sql_event);
  } else if (alter_table_stmt->alter_type() == ADD_FULLTEXT_INDEX) {
    return handle_add_fulltext_index(sql_event);
  }
  LOG_WARN("Unknown alter table type: %d", static_cast<int>(alter_table_stmt->alter_type()));
  return RC::INVALID_ARGUMENT;
}

RC AlterTableExecutor::handle_add_fulltext_index(SQLStageEvent *sql_event) {
    RC rc = RC::SUCCESS;
    Stmt *stmt = sql_event->stmt();
    AlterTableStmt *alter_table_stmt = static_cast<AlterTableStmt *>(stmt);
    Session *session = sql_event->session_event()->session();
    Db* db = session->get_current_db();
    string table_name = alter_table_stmt->table_name();
    string attr_name = alter_table_stmt->old_attr_name(); // here old_attr_name stores index name
    string tmp_index_name = alter_table_stmt->new_table_name(); // here new_table_name stores attribute name

    Table* table = db->find_table(table_name.c_str());
    if (table == nullptr) {
        LOG_WARN("Table %s not found", table_name.c_str());
        return RC::SCHEMA_TABLE_NOT_EXIST;
    }

   
    vector<const FieldMeta*> field_metas;
    const FieldMeta* field_meta = table->table_meta().field(attr_name.c_str());
    if (field_meta == nullptr) {
        LOG_WARN("Field %s not found in table %s", attr_name.c_str(), table_name.c_str());
        return RC::SCHEMA_FIELD_NOT_EXIST;
    }
    field_metas.push_back(field_meta);
    if (field_meta->type() != AttrType::TEXTS && field_meta->type() != AttrType::CHARS) {
        LOG_WARN("Fulltext index can only be created on TEXT or VARCHAR fields, but field %s is of type %d",
                 attr_name.c_str(), static_cast<int>(field_meta->type()));
        return RC::INVALID_ARGUMENT;
    }
    string index_name = "fulltext_" + tmp_index_name;
    rc = table->create_index(session->current_trx(), field_metas,index_name.c_str(),false);
    if (rc != RC::SUCCESS) {
        LOG_WARN("Failed to create fulltext index %s on table %s", index_name.c_str(), table_name.c_str());
        return rc;
    }

    return rc; 
}

RC AlterTableExecutor::rename_table(SQLStageEvent *sql_event,string old_table_name, string new_table_name) {
    RC rc = RC::SUCCESS;
    // Stmt *stmt = sql_event->stmt();
    // AlterTableStmt *alter_table_stmt = static_cast<AlterTableStmt *>(stmt);
    Session *session = sql_event->session_event()->session();
    Db* db = session->get_current_db();
    //string old_table_name = alter_table_stmt->table_name();
    string base_dir = db->path();
    string table_file_path = table_meta_file(base_dir.c_str(), old_table_name.c_str());
    string table_data_file_path = table_data_file(base_dir.c_str(), old_table_name.c_str());

    
    //string new_table_name = alter_table_stmt->new_table_name();

    Table* table = db->find_table(old_table_name.c_str());
    if (table == nullptr) {
        LOG_WARN("Table %s not found", old_table_name.c_str());
        return RC::SCHEMA_TABLE_NOT_EXIST;
    }
    TableMeta& table_meta = const_cast<TableMeta&>(table->table_meta());
    rc = table_meta.rename(old_table_name,new_table_name,base_dir);
    if (rc != RC::SUCCESS) {
        LOG_WARN("Failed to rename table %s to %s", old_table_name.c_str(), new_table_name.c_str());
        return rc;
    }

    // 修改db中的表名索引
    unordered_map<string,Table*>& opened_tables = const_cast<unordered_map<string,Table*>&>( db->opened_tables());
    opened_tables.erase(old_table_name);
    opened_tables[new_table_name] = table;
    return rc; 
}
    

RC AlterTableExecutor::handle_rename_table(SQLStageEvent *sql_event) { 
    RC rc = RC::SUCCESS;
    Stmt *stmt = sql_event->stmt();
    AlterTableStmt *alter_table_stmt = static_cast<AlterTableStmt *>(stmt);
   
    string old_table_name = alter_table_stmt->table_name();
    string new_table_name = alter_table_stmt->new_table_name();
    rc = rename_table(sql_event,old_table_name,new_table_name);
    if (rc != RC::SUCCESS) {
        LOG_WARN("Failed to rename table %s to %s", old_table_name.c_str(), new_table_name.c_str());
    }

    return rc; 
}



RC AlterTableExecutor::handle_add_column(SQLStageEvent *sql_event) { 
  RC rc = RC::SUCCESS;
  Stmt *stmt = sql_event->stmt();
  AlterTableStmt *alter_table_stmt = static_cast<AlterTableStmt *>(stmt);
  Session *session = sql_event->session_event()->session();
  Db* db = session->get_current_db();
  string old_table_name = alter_table_stmt->table_name();
  string new_table_name = "tmp_"+to_string(random()) + "_" + old_table_name;
  string base_dir = db->path();
  string table_file_path = table_meta_file(base_dir.c_str(), old_table_name.c_str());
  string table_data_file_path = table_data_file(base_dir.c_str(), old_table_name.c_str());

  Table* table = db->find_table(old_table_name.c_str());
  TableMeta& table_meta = const_cast<TableMeta&>(table->table_meta());
  int sys_field_num = table_meta.sys_field_num();
  int32_t old_id = table_meta.table_id();
  vector<AttrInfoSqlNode> attr_nodes;
  for (int i = sys_field_num; i < table_meta.field_num()-1; i++) {
    AttrInfoSqlNode attr_node;
    const FieldMeta* field_meta = table_meta.field(i);
    attr_node.name = field_meta->name();
    attr_node.type = field_meta->type();
    attr_node.length = field_meta->len();
    attr_node.is_nullable = field_meta->nullable();
    attr_nodes.push_back(attr_node);
  }
  attr_nodes.push_back(alter_table_stmt->attr_info());

  vector<string> primary_keys = table_meta.primary_keys();
  StorageFormat storage_format = table_meta.storage_format();
  //StorageEngine storage_engine = table_meta.storage_engine();
  // 1. 创建新表
  db->create_table(new_table_name.c_str(), attr_nodes, primary_keys, storage_format);
  db->sync();
  Table* new_table = db->find_table(new_table_name.c_str());

  // 创建索引
  for (int i = 0; i < table_meta.index_num(); i++) {
    const IndexMeta* index_meta = table_meta.index(i);
    vector<const FieldMeta*> field_metas;
    for (const string& field_name : index_meta->field_names()) {
      const FieldMeta* field_meta = new_table->table_meta().field(field_name.c_str());
      field_metas.push_back(field_meta);
    }
    rc = new_table->create_index(session->current_trx(), field_metas, index_meta->name(), index_meta->is_unique());
    if (rc != RC::SUCCESS) {
      LOG_WARN("Failed to create index %s on table %s", index_meta->name(), new_table_name.c_str());
      db->drop_table(new_table_name.c_str());
      db->sync();
      return rc;
    }
  }

  // 2. 复制数据
  RecordScanner* scanner = nullptr;
  rc = table->get_record_scanner(scanner, session->current_trx(), ReadWriteMode::READ_ONLY);
  if (rc != RC::SUCCESS) {
    LOG_WARN("Failed to create record scanner for table %s", old_table_name.c_str());
    return rc;
  }
  Record record;
  while (scanner->next(record) == RC::SUCCESS) {
    vector<Value> values;
    table->engine()->record_to_values(record, values);
    Value new_value;
    new_value.set_null();
    values.push_back(new_value);
    Record new_record;
    rc = new_table->make_record(values.size(), values.data(), new_record);
    if (rc != RC::SUCCESS) {
      LOG_WARN("Failed to make record for table %s", new_table_name.c_str());
      RC rc2 = scanner->close_scan();
      if (rc2 != RC::SUCCESS) {
        LOG_WARN("failed to close record scanner");
      }
      delete scanner;

      db->drop_table(new_table_name.c_str());
      db->sync();
      return rc;
    }
    rc = new_table->insert_record(new_record, values);
    if (rc != RC::SUCCESS) {
      LOG_WARN("Failed to insert record into table %s", new_table_name.c_str());
      RC rc2 = scanner->close_scan();
      if (rc2 != RC::SUCCESS) {
        LOG_WARN("failed to close record scanner");
      }
      delete scanner;
      db->drop_table(new_table_name.c_str());
      db->sync();
      return rc;
    }
  }
  RC rc2 = scanner->close_scan();
  if (rc2 != RC::SUCCESS) {
    LOG_WARN("failed to close record scanner");
  }
  delete scanner;

  // 3. 删除旧表，重命名新表
  db->drop_table(old_table_name.c_str());
  db->sync();
  TableMeta& new_meta = const_cast<TableMeta&>(new_table->table_meta());
  new_meta.set_table_id(old_id);
  rename_table(sql_event, new_table_name, old_table_name);
  return rc;
 }

RC AlterTableExecutor::handle_drop_column(SQLStageEvent *sql_event) { 
  RC rc = RC::SUCCESS;
  Stmt *stmt = sql_event->stmt();
  AlterTableStmt *alter_table_stmt = static_cast<AlterTableStmt *>(stmt);
  Session *session = sql_event->session_event()->session();
  Db* db = session->get_current_db();
  string old_table_name = alter_table_stmt->table_name();
  string new_table_name = "tmp_"+old_table_name;
  string base_dir = db->path();
  string table_file_path = table_meta_file(base_dir.c_str(), old_table_name.c_str());
  string table_data_file_path = table_data_file(base_dir.c_str(), old_table_name.c_str());
  string drop_attr_name = alter_table_stmt->old_attr_name();
  Table* table = db->find_table(old_table_name.c_str());
  
  TableMeta& table_meta = const_cast<TableMeta&>(table->table_meta());
  int32_t old_id = table_meta.table_id();
  int sys_field_num = table_meta.sys_field_num();
  vector<AttrInfoSqlNode> attr_nodes;
  for (int i = sys_field_num; i < table_meta.field_num()-1; i++) {
    const FieldMeta* field_meta = table_meta.field(i);
    if (field_meta->name() == drop_attr_name) {
      continue;
    }
    AttrInfoSqlNode attr_node;
    attr_node.name = field_meta->name();
    attr_node.type = field_meta->type();
    attr_node.length = field_meta->len();
    attr_node.is_nullable = field_meta->nullable();
    attr_nodes.push_back(attr_node);
  }
  vector<string> primary_keys = table_meta.primary_keys();
  StorageFormat storage_format = table_meta.storage_format();
  //StorageEngine storage_engine = table_meta.storage_engine();
  // 1. 创建新表
  db->create_table(new_table_name.c_str(), attr_nodes, primary_keys, storage_format);
  db->sync();
  Table* new_table = db->find_table(new_table_name.c_str());
  // 创建索引
  for (int i = 0; i < table_meta.index_num(); i++) {
    const IndexMeta* index_meta = table_meta.index(i);
    vector<const FieldMeta*> field_metas;
    for (const string& field_name : index_meta->field_names()) {
      if (field_name == drop_attr_name) {
        continue;
      }
      const FieldMeta* field_meta = new_table->table_meta().field(field_name.c_str());
      field_metas.push_back(field_meta);
    }
    if(field_metas.empty()) {
      continue; // 索引中所有字段都被删除，跳过该索引
    }
    rc = new_table->create_index(session->current_trx(), field_metas, index_meta->name(), index_meta->is_unique());
    if (rc != RC::SUCCESS) {
      LOG_WARN("Failed to create index %s on table %s", index_meta->name(), new_table_name.c_str());
      db->drop_table(new_table_name.c_str());
      db->sync();
      return rc;
    }
  }
  // 2. 复制数据
  RecordScanner* scanner = nullptr;
  rc = table->get_record_scanner(scanner, session->current_trx(), ReadWriteMode::READ_ONLY);
  if (rc != RC::SUCCESS) {
    LOG_WARN("Failed to create record scanner for table %s", old_table_name.c_str());
    return rc;
  }
  Record record;
  while (scanner->next(record) == RC::SUCCESS) {
    vector<Value> values;
    table->engine()->record_to_values(record, values);
    vector<Value> new_values;
    for (size_t i = 0; i < values.size(); i++) {
      const FieldMeta* field_meta = table_meta.field(i + sys_field_num);
      if (field_meta->name() == drop_attr_name) {
        continue;
      }
      new_values.push_back(values[i]);
    }
    Record new_record;
    rc = new_table->make_record(new_values.size(), new_values.data(), new_record);
    if (rc != RC::SUCCESS) {
      LOG_WARN("Failed to make record for table %s", new_table_name.c_str());
      RC rc2 = scanner->close_scan();
      if (rc2 != RC::SUCCESS) {
        LOG_WARN("failed to close record scanner");
      }
      delete scanner;
      db->drop_table(new_table_name.c_str());
      db->sync();
      return rc;
  }
    rc = new_table->insert_record(new_record, new_values);
    if (rc != RC::SUCCESS) {
      LOG_WARN("Failed to insert record into table %s", new_table_name.c_str());
     RC rc2 = scanner->close_scan();
      if (rc2 != RC::SUCCESS) {
        LOG_WARN("failed to close record scanner");
      }
      delete scanner;
      db->drop_table(new_table_name.c_str());
      db->sync();
      return rc;
    }
  }
  RC rc2 = scanner->close_scan();
  if (rc2 != RC::SUCCESS) {
    LOG_WARN("failed to close record scanner");
  }
  delete scanner;
  // 3. 删除旧表，重命名新表
  db->drop_table(old_table_name.c_str());
  db->sync();
  TableMeta& new_meta = const_cast<TableMeta&>(new_table->table_meta());
  new_meta.set_table_id(old_id);
  rename_table(sql_event, new_table_name, old_table_name);

  return rc;
}

RC AlterTableExecutor::handle_change_column(SQLStageEvent *sql_event) { 
  RC rc = RC::SUCCESS;

  Stmt *stmt = sql_event->stmt();
  AlterTableStmt *alter_table_stmt = static_cast<AlterTableStmt *>(stmt);
  Session *session = sql_event->session_event()->session();
  Db* db = session->get_current_db();
  string old_table_name = alter_table_stmt->table_name();
  string base_dir = db->path();
  string table_file_path = table_meta_file(base_dir.c_str(), old_table_name.c_str());
  string table_data_file_path = table_data_file(base_dir.c_str(), old_table_name.c_str());
  string old_attr_name = alter_table_stmt->old_attr_name();
  string new_attr_name = alter_table_stmt->attr_info().name;
  Table* table = db->find_table(old_table_name.c_str());
  TableMeta& table_meta = const_cast<TableMeta&>(table->table_meta());

  rc = table_meta.change_col_name(old_attr_name, new_attr_name, base_dir);
  if (rc != RC::SUCCESS) {
    LOG_WARN("Failed to change column name from %s to %s", old_attr_name.c_str(), new_attr_name.c_str());
    return rc;
  }

  return rc;
}