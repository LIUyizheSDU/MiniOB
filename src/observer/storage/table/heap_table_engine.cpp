/* Copyright (c) 2021 Xie Meiyi(xiemeiyi@hust.edu.cn) and OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "storage/table/heap_table_engine.h"
#include "storage/record/heap_record_scanner.h"
#include "common/log/log.h"
#include "storage/index/bplus_tree_index.h"
#include "storage/common/meta_util.h"
#include "storage/db/db.h"
#include "heap_table_engine.h"
#include "storage/index/full_text_index.h"


HeapTableEngine::~HeapTableEngine()
{
  if (record_handler_ != nullptr) {
    delete record_handler_;
    record_handler_ = nullptr;
  }

  if (data_buffer_pool_ != nullptr) {
    data_buffer_pool_->close_file();
    data_buffer_pool_ = nullptr;
  }

  for (vector<Index *>::iterator it = indexes_.begin(); it != indexes_.end(); ++it) {
    Index *index = *it;
    delete index;
  }
  indexes_.clear();

  LOG_INFO("Table has been closed: %s", table_meta_->name());
}
RC HeapTableEngine::insert_record_without_index(Record &record,RID old, vector<Value> &values,pair<int,Value>& p,unordered_map<int,unordered_set<Value>>& unique_map)
{
  for(int i=0;i<values.size();i++) {
    if(values[i].length()>65535) {
      return RC::INVALID_ARGUMENT;
    }
  }
  RC rc = RC::SUCCESS;
  rc    = record_handler_->insert_record(record.data(), table_meta_->record_size(), &record.rid());
  if (rc != RC::SUCCESS) {
    LOG_ERROR("Insert record failed. table name=%s, rc=%s", table_meta_->name(), strrc(rc));
    return rc;
  }
  for(Index* index_: indexes_) {
    if(index_->index_meta().is_unique()) {
      ASSERT(index_->index_meta().fields().size()==1,"unique index only support one field here");
      string name = index_->index_meta().fields()[0];
      const FieldMeta* field_meta = table_meta_->field(name.c_str());
      p.second = values[field_meta->field_id()];
      if(unique_map[p.first].find(p.second)!=unique_map[p.first].end()) {
        rc = RC::UNIQUE_KEY_VIOLATION;
        return rc;
      }
      rc = index_->check_entry(record.data(), &old, values);
      if(rc==RC::SUCCESS) {
        return rc;
      }
      break;
    }
  }
  // rc = insert_entry_of_indexes(record.data(), record.rid(), values);  // 插入索引数据
  // RC rc2;
  // if (rc != RC::SUCCESS) {  // 可能出现了键值重复
  //   if(rc!=RC::UNIQUE_KEY_VIOLATION)
  //   {
  //     rc2 = delete_entry_of_indexes(record.data(), record.rid(),values, false /*error_on_not_exists*/);
  //     if (rc2 != RC::SUCCESS) {
  //       LOG_ERROR("Failed to rollback index data when insert index entries failed. table name=%s, rc=%d:%s",
  //                 table_meta_->name(), rc2, strrc(rc2));
  //     }
  //   }
  //   rc2 = record_handler_->delete_record(&record.rid());
  //   if (rc2 != RC::SUCCESS) {
  //     LOG_PANIC("Failed to rollback record data when insert index entries failed. table name=%s, rc=%d:%s",
  //               table_meta_->name(), rc2, strrc(rc2));
  //   }
  // }
  return rc;
}
RC HeapTableEngine::insert_record(Record &record, vector<Value> &values)
{
  for(int i=0;i<values.size();i++) {
    if(values[i].length()>65535) {
      return RC::INVALID_ARGUMENT;
    }
  }
  RC rc = RC::SUCCESS;
  rc    = record_handler_->insert_record(record.data(), table_meta_->record_size(), &record.rid());
  if (rc != RC::SUCCESS) {
    LOG_ERROR("Insert record failed. table name=%s, rc=%s", table_meta_->name(), strrc(rc));
    return rc;
  }

  rc = insert_entry_of_indexes(record.data(), record.rid(), values);  // 插入索引数据
  RC rc2;
  if (rc != RC::SUCCESS) {  // 可能出现了键值重复
    if(rc!=RC::UNIQUE_KEY_VIOLATION)
    {
      rc2 = delete_entry_of_indexes(record.data(), record.rid(),values, false /*error_on_not_exists*/);
      if (rc2 != RC::SUCCESS) {
        LOG_ERROR("Failed to rollback index data when insert index entries failed. table name=%s, rc=%d:%s",
                  table_meta_->name(), rc2, strrc(rc2));
      }
    }
    rc2 = record_handler_->delete_record(&record.rid());
    if (rc2 != RC::SUCCESS) {
      LOG_PANIC("Failed to rollback record data when insert index entries failed. table name=%s, rc=%d:%s",
                table_meta_->name(), rc2, strrc(rc2));
    }
  }
  return rc;
}

RC HeapTableEngine::visit_record(const RID &rid, function<bool(Record &)> visitor)
{
  return record_handler_->visit_record(rid, visitor);
}

RC HeapTableEngine::get_record(const RID &rid, Record &record)
{
  RC rc = record_handler_->get_record(rid, record);
  if (rc != RC::SUCCESS) {
    LOG_WARN("failed to visit record. rid=%s, table=%s, rc=%s", rid.to_string().c_str(), table_meta_->name(), strrc(rc));
    return rc;
  }

  return rc;
}

RC HeapTableEngine::delete_record(const Record &record, vector<Value> &values)
{
  RC rc = RC::SUCCESS;
  record_to_values(record, values);
  for (Index *index : indexes_) {
    rc = index->delete_entry(record.data(), &record.rid(), values);
    ASSERT(RC::SUCCESS == rc,
           "failed to delete entry from index. table name=%s, index name=%s, rid=%s, rc=%s",
           table_meta_->name(), index->index_meta().name(), record.rid().to_string().c_str(), strrc(rc));
  }
  rc = record_handler_->delete_record(&record.rid());
  return rc;
}

RC HeapTableEngine::update_record(const Record &old_record, Record &new_record, vector<Value> &old_values, vector<Value> &new_values) {
    RC rc = RC::SUCCESS;
    //delete 会调用record_to_values(old_record, old_values);
    //record_to_values(old_record, old_values);
    record_to_values(new_record, new_values);
    rc = HeapTableEngine::delete_record(old_record, old_values);
    if (rc != RC::SUCCESS) {
        LOG_ERROR("Failed to delete old record. table name=%s, rc=%s", table_meta_->name(), strrc(rc));
        return rc;
    }
    rc = HeapTableEngine::insert_record(new_record, new_values);
    if (rc != RC::SUCCESS) {
        LOG_ERROR("Failed to insert new record. table name=%s, rc=%s", table_meta_->name(), strrc(rc));
        return rc;
    }
    return rc;
 }
RC HeapTableEngine::get_record_scanner(RecordScanner *&scanner, Trx *trx, ReadWriteMode mode)
{
  scanner = new HeapRecordScanner(table_, *data_buffer_pool_, trx, db_->log_handler(), mode, nullptr);
  RC rc = scanner->open_scan();
  if (rc != RC::SUCCESS) {
    LOG_ERROR("failed to open scanner. rc=%s", strrc(rc));
  }
  return rc;
}

RC HeapTableEngine::get_chunk_scanner(ChunkFileScanner &scanner, Trx *trx, ReadWriteMode mode)
{
  RC rc = scanner.open_scan_chunk(table_, *data_buffer_pool_, db_->log_handler(), mode);
  if (rc != RC::SUCCESS) {
    LOG_ERROR("failed to open scanner. rc=%s", strrc(rc));
  }
  return rc;
}

RC HeapTableEngine::record_to_values(const Record &record, vector<Value> &values)
{
  values.clear();
  const vector<FieldMeta> *all_fields = table_meta_->field_metas();
  
  for (int i = table_meta_->sys_field_num(); i < all_fields->size(); ++i) {
    const FieldMeta &field_meta = all_fields->at(i);
    Value value;
    if(field_meta.type() == AttrType::TEXTS) {
      // 处理 TEXT 类型
      TextData text_data;
      memcpy(&text_data, record.data() + field_meta.offset(), sizeof(TextData));
      RC rc = table_->load_text(&text_data);
      if (rc != RC::SUCCESS) {
        LOG_ERROR("Failed to load text data. table name=%s, rc=%s", table_meta_->name(), strrc(rc));
        return rc;
      }
      value.set_type(AttrType::CHARS);
      value.set_data(text_data.str, static_cast<int>(strlen(text_data.str)));
      values.push_back(value);
    } 
    else if (field_meta.type() == AttrType::VECTORS) {
      VectorData disk_vd;
      memcpy(&disk_vd, record.data() + field_meta.offset(), VectorData::field_size);

      float *vec = new float[disk_vd.dim];
      string vf  = table_->vector_data_file();
      int fd     = ::open(vf.c_str(), O_RDONLY | O_CLOEXEC);
      if (fd < 0) {
        LOG_ERROR("open vector file %s failed: %s", vf.c_str(), strerror(errno));
        delete[] vec;
        return RC::IOERR_OPEN;
      }
      if (pread(fd, vec, sizeof(float) * disk_vd.dim,
                disk_vd.offset + sizeof(size_t)) != sizeof(float) * disk_vd.dim) {
        close(fd);
        delete[] vec;
        return RC::IOERR_READ;
      }
      close(fd);

      VectorData mem_vd{disk_vd.offset, disk_vd.dim, vec};
      value.set_vector(mem_vd, true);   // Value 接管内存
      values.push_back(value);
    } 
    else {
      value.set_type(field_meta.type());
      value.set_data(record.data() + field_meta.offset(), field_meta.len());
      values.push_back(value);
    }
  }
  NullMap null_map(values.back().get_int());
  values.pop_back();  // Remove the null bitmap from the values
  for (int i = 0; i < all_fields->size() - 1; ++i) {
    if (null_map.is_null(i)) {
      Value null_value;
      null_value.set_null();
      values[i] = null_value;  // Set the value to NULL if it is marked as NULL in the bitmap
    }
  }
  
  return RC::SUCCESS;
  
}

RC HeapTableEngine::create_index(Trx *trx,const vector<const FieldMeta *> &field_metas, const char *index_name, bool is_unique)
{
  if (common::is_blank(index_name) || field_metas.empty()) {
    LOG_INFO("Invalid input arguments, table name is %s, index_name is blank or attribute_name is blank", table_meta_->name());
    return RC::INVALID_ARGUMENT;
  }

  IndexMeta new_index_meta;

  RC rc = new_index_meta.init(index_name, field_metas, is_unique);
  if (rc != RC::SUCCESS) {
    LOG_INFO("Failed to init IndexMeta in table:%s, index_name:%s, field_name:%s",
             table_meta_->name(), index_name, field_metas[0]->name());
    return rc;
  }

  int name_len = strlen(index_name);
  for (Index *index : indexes_) {
    if (strncmp(index->index_meta().name(), index_name, name_len) == 0) {
      LOG_WARN("Index already exists. table name=%s, index name=%s", table_meta_->name(), index_name);
      return RC::INVALID_ARGUMENT;
    }
  }

  // TODO: 利用多态合为一段代码

  if (name_len > 8 && index_name[0] == 'f' && index_name[1] == 'u' && index_name[2] == 'l' &&
      index_name[3] == 'l' && index_name[4] == 't' && index_name[5] == 'e' &&
      index_name[6] == 'x' && index_name[7] == 't') {
    // fulltext index
        FullTextIndex *fulltext_index = new FullTextIndex();
        string         index_file     = table_index_file(db_->path().c_str(), table_meta_->name(), index_name);
        rc = fulltext_index->create(table_, index_file.c_str(), new_index_meta, field_metas);
        if (rc != RC::SUCCESS) {
          delete fulltext_index;
          LOG_ERROR("Failed to create fulltext index. file name=%s, rc=%d:%s", index_file.c_str(), rc, strrc(rc));
          return rc;
        }
        RecordScanner *scanner = nullptr;
        rc = get_record_scanner(scanner, trx, ReadWriteMode::READ_ONLY);
        if (rc != RC::SUCCESS) {
          LOG_WARN("failed to create scanner while creating fulltext index. table=%s, index=%s, rc=%s", 
                  table_meta_->name(), index_name, strrc(rc));
          return rc;
        }
        Record record;
        while (OB_SUCC(rc = scanner->next(record))) {
          vector<Value> values;
          record_to_values(record, values);
          rc = fulltext_index->insert_entry(record.data(), &record.rid(), values);
          if (rc != RC::SUCCESS) {
            LOG_WARN("failed to insert record into fulltext index while creating index. table=%s, index=%s, rc=%s",
                    table_meta_->name(), index_name, strrc(rc));
            return rc;
          }
        }
        if (RC::RECORD_EOF == rc) {
          rc = RC::SUCCESS;
        } else {
          LOG_WARN("failed to insert record into fulltext index while creating index. table=%s, index=%s, rc=%s",
                  table_meta_->name(), index_name, strrc(rc));
          return rc;
        }
        scanner->close_scan();
        delete scanner;
        LOG_INFO("inserted all records into new fulltext index. table=%s, index=%s", table_meta_->name(), index_name);
        indexes_.push_back(fulltext_index);

    
  } else {
       // 创建索引相关数据
      BplusTreeIndex *index      = new BplusTreeIndex();
      string          index_file = table_index_file(db_->path().c_str(), table_meta_->name(), index_name);

      rc = index->create(table_, index_file.c_str(), new_index_meta, field_metas);
      if (rc != RC::SUCCESS) {
        delete index;
        LOG_ERROR("Failed to create bplus tree index. file name=%s, rc=%d:%s", index_file.c_str(), rc, strrc(rc));
        return rc;
      }

      // 遍历当前的所有数据，插入这个索引
      RecordScanner *scanner = nullptr;
      rc = get_record_scanner(scanner, trx, ReadWriteMode::READ_ONLY);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to create scanner while creating index. table=%s, index=%s, rc=%s", 
                table_meta_->name(), index_name, strrc(rc));
        return rc;
      }

      Record record;
      while (OB_SUCC(rc = scanner->next(record))) {

        vector<Value> values;
        record_to_values(record, values);
        rc = index->insert_entry(record.data(), &record.rid(), values);
        if (rc != RC::SUCCESS) {
          LOG_WARN("failed to insert record into index while creating index. table=%s, index=%s, rc=%s",
                  table_meta_->name(), index_name, strrc(rc));
          return rc;
        }
      }
      if (RC::RECORD_EOF == rc) {
        rc = RC::SUCCESS;
      } else {
        LOG_WARN("failed to insert record into index while creating index. table=%s, index=%s, rc=%s",
                table_meta_->name(), index_name, strrc(rc));
        return rc;
      }
      scanner->close_scan();
      delete scanner;
      LOG_INFO("inserted all records into new index. table=%s, index=%s", table_meta_->name(), index_name);

      indexes_.push_back(index);
  }

 

  /// 接下来将这个索引放到表的元数据中
  TableMeta new_table_meta(*table_meta_);
  rc = new_table_meta.add_index(new_index_meta);
  if (rc != RC::SUCCESS) {
    LOG_ERROR("Failed to add index (%s) on table (%s). error=%d:%s", index_name, table_meta_->name(), rc, strrc(rc));
    return rc;
  }

  /// 内存中有一份元数据，磁盘文件也有一份元数据。修改磁盘文件时，先创建一个临时文件，写入完成后再rename为正式文件
  /// 这样可以防止文件内容不完整
  // 创建元数据临时文件
  string  tmp_file = table_meta_file(db_->path().c_str(), table_meta_->name()) + ".tmp";
  fstream fs;
  fs.open(tmp_file, ios_base::out | ios_base::binary | ios_base::trunc);
  if (!fs.is_open()) {
    LOG_ERROR("Failed to open file for write. file name=%s, errmsg=%s", tmp_file.c_str(), strerror(errno));
    return RC::IOERR_OPEN;  // 创建索引中途出错，要做还原操作
  }
  if (new_table_meta.serialize(fs) < 0) {
    LOG_ERROR("Failed to dump new table meta to file: %s. sys err=%d:%s", tmp_file.c_str(), errno, strerror(errno));
    return RC::IOERR_WRITE;
  }
  fs.close();

  // 覆盖原始元数据文件
  string meta_file = table_meta_file(db_->path().c_str(), table_meta_->name());

  int ret = rename(tmp_file.c_str(), meta_file.c_str());
  if (ret != 0) {
    LOG_ERROR("Failed to rename tmp meta file (%s) to normal meta file (%s) while creating index (%s) on table (%s). "
              "system error=%d:%s",
              tmp_file.c_str(), meta_file.c_str(), index_name, table_meta_->name(), errno, strerror(errno));
    return RC::IOERR_WRITE;
  }

  table_meta_->swap(new_table_meta);

  LOG_INFO("Successfully added a new index (%s) on the table (%s)", index_name, table_meta_->name());
  return rc;
}
RC HeapTableEngine::remove_index(const char *index_name)
{
  for (auto it = indexes_.begin(); it != indexes_.end(); ++it) {
    Index *index = *it;
    if (0 == strcmp(index->index_meta().name(), index_name)) {
      delete index;
      indexes_.erase(it);
      LOG_INFO("Successfully removed index (%s) from the table (%s)", index_name, table_meta_->name());
      return RC::SUCCESS;
    }
  }
  return RC::INVALID_ARGUMENT;
}
RC HeapTableEngine::insert_entry_of_indexes(const char *record, const RID &rid,vector<Value> &values)
{
  RC rc = RC::SUCCESS;
  for (Index *index : indexes_) {
    rc = index->insert_entry(record, &rid, values);
    if (rc != RC::SUCCESS) {
      break;
    }
  }
  return rc;
}

RC HeapTableEngine::delete_entry_of_indexes(const char *record, const RID &rid, vector<Value> &values, bool error_on_not_exists)
{
  RC rc = RC::SUCCESS;
  for (Index *index : indexes_) {
    rc = index->delete_entry(record, &rid, values);
    if (rc != RC::SUCCESS) {
      if (rc != RC::RECORD_INVALID_KEY || !error_on_not_exists) {
        break;
      }
    }
  }
  return rc;
}

RC HeapTableEngine::sync()
{
  RC rc = RC::SUCCESS;
  for (Index *index : indexes_) {
    rc = index->sync();
    if (rc != RC::SUCCESS) {
      LOG_ERROR("Failed to flush index's pages. table=%s, index=%s, rc=%d:%s",
          table_meta_->name(),
          index->index_meta().name(),
          rc,
          strrc(rc));
      return rc;
    }
  }

  rc = data_buffer_pool_->flush_all_pages();
  LOG_INFO("Sync table over. table=%s", table_meta_->name());
  return rc;
}

Index *HeapTableEngine::find_index(const char *index_name) const
{
  for (Index *index : indexes_) {
    if (0 == strcmp(index->index_meta().name(), index_name)) {
      return index;
    }
  }
  return nullptr;
}
Index *HeapTableEngine::find_index_by_field(const char *field_name) const
{
  const IndexMeta *index_meta = table_meta_->find_index_by_field(field_name);
  if (index_meta != nullptr) {
    return this->find_index(index_meta->name());
  }
  return nullptr;
}

RC HeapTableEngine::init()
{
  string data_file = table_data_file(db_->path().c_str(), table_meta_->name());

  BufferPoolManager &bpm = db_->buffer_pool_manager();
  RC                 rc  = bpm.open_file(db_->log_handler(), data_file.c_str(), data_buffer_pool_);
  if (rc != RC::SUCCESS) {
    LOG_ERROR("Failed to open disk buffer pool for file:%s. rc=%d:%s", data_file.c_str(), rc, strrc(rc));
    return rc;
  }

  record_handler_ = new RecordFileHandler(table_meta_->storage_format());

  rc = record_handler_->init(*data_buffer_pool_, db_->log_handler(), table_meta_);
  if (rc != RC::SUCCESS) {
    LOG_ERROR("Failed to init record handler. rc=%s", strrc(rc));
    delete record_handler_;
    record_handler_ = nullptr;
    return rc;
  }

  return rc;
}

RC HeapTableEngine::open()
{
  RC rc = RC::SUCCESS;
  init();
  const int index_num = table_meta_->index_num();
  for (int i = 0; i < index_num; i++) {
    const IndexMeta *index_meta = table_meta_->index(i);
    //const FieldMeta *field_meta = table_meta_->field(index_meta->field());
    vector<const FieldMeta *> field_metas;
    for (const string &field_name : index_meta->field_names()) {
      const FieldMeta *field_meta = table_meta_->field(field_name.c_str());
      if (field_meta == nullptr) {
        LOG_ERROR("Found invalid index meta info which has a non-exists field. table=%s, index=%s, field=%s",
                  table_meta_->name(), index_meta->name(), field_name.c_str());
        // skip cleanup
        //  do all cleanup action in destructive Table function
        return RC::INTERNAL;
      }
      field_metas.push_back(field_meta);
    }
    if (field_metas.empty()) {
      LOG_ERROR("field_metas is empty, table=%s, index=%s",
                table_meta_->name(), index_meta->name());
      // skip cleanup
      //  do all cleanup action in destructive Table function
      return RC::INTERNAL;
    }

    const char* idx_name = index_meta->name();
    int len = strlen(idx_name);
    bool found_fulltext_index = false;
    if(len>8 && idx_name[0]=='f' && idx_name[1]=='u' && idx_name[2]=='l' && idx_name[3]=='l' &&
       idx_name[4]=='t' && idx_name[5]=='e' && idx_name[6]=='x' && idx_name[7]=='t') {
      // fulltext index
      found_fulltext_index = true;
    }

    if (found_fulltext_index) {
      //continue; // fulltext index is not opened here
      FullTextIndex *index      = new FullTextIndex();
      string          index_file = table_index_file(db_->path().c_str(), table_meta_->name(), index_meta->name());
      rc = index->open(table_, index_file.c_str(), *index_meta, field_metas);
      if (rc != RC::SUCCESS) {
        delete index;
        LOG_ERROR("Failed to open index. table=%s, index=%s, file=%s, rc=%s",
                  table_meta_->name(), index_meta->name(), index_file.c_str(), strrc(rc));
        // skip cleanup
        //  do all cleanup action in destructive Table function.
        return rc;
      }
      indexes_.push_back(index);

    } else {
      BplusTreeIndex *index      = new BplusTreeIndex();
      string          index_file = table_index_file(db_->path().c_str(), table_meta_->name(), index_meta->name());

      rc = index->open(table_, index_file.c_str(), *index_meta, field_metas);
      if (rc != RC::SUCCESS) {
        delete index;
        LOG_ERROR("Failed to open index. table=%s, index=%s, file=%s, rc=%s",
                  table_meta_->name(), index_meta->name(), index_file.c_str(), strrc(rc));
        // skip cleanup
        //  do all cleanup action in destructive Table function.
        return rc;
      }
      indexes_.push_back(index);
      }

    
  }
  return rc;
}
