/* Copyright (c) 2021 Xie Meiyi(xiemeiyi@hust.edu.cn) and OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

//
// Created by Meiyi & Wangyunlai on 2021/5/13.
//

#include <limits.h>
#include <string.h>

#include "common/defs.h"
#include "common/lang/string.h"
#include "common/lang/span.h"
#include "common/lang/algorithm.h"
#include "common/log/log.h"
#include "common/global_context.h"
#include "storage/db/db.h"
#include "storage/buffer/disk_buffer_pool.h"
#include "storage/common/condition_filter.h"
#include "storage/common/meta_util.h"
#include "storage/index/bplus_tree_index.h"
#include "storage/index/index.h"
#include "storage/record/record_manager.h"
#include "storage/table/table.h"
#include "storage/trx/trx.h"
#include "storage/record/heap_record_scanner.h"
#include "storage/record/lsm_record_scanner.h"
#include "storage/table/heap_table_engine.h"
#include "storage/table/lsm_table_engine.h"
#include "table.h"
#include "common/null_map.h"
Table::~Table() {}

RC Table::create(Db *db, int32_t table_id, const char *path, const char *name, const char *base_dir,
    span<const AttrInfoSqlNode> attributes, const vector<string> &primary_keys, StorageFormat storage_format,
    StorageEngine storage_engine)
{
  if (table_id < 0) {
    LOG_WARN("invalid table id. table_id=%d, table_name=%s", table_id, name);
    return RC::INVALID_ARGUMENT;
  }

  if (common::is_blank(name)) {
    LOG_WARN("Name cannot be empty");
    return RC::INVALID_ARGUMENT;
  }
  LOG_INFO("Begin to create table %s:%s", base_dir, name);

  if (attributes.size() == 0) {
    LOG_WARN("Invalid arguments. table_name=%s, attribute_count=%d", name, attributes.size());
    return RC::INVALID_ARGUMENT;
  }

  RC rc = RC::SUCCESS;

  // 使用 table_name.table记录一个表的元数据
  // 判断表文件是否已经存在
  int fd = ::open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
  if (fd < 0) {
    if (EEXIST == errno) {
      LOG_ERROR("Failed to create table file, it has been created. %s, EEXIST, %s", path, strerror(errno));
      return RC::SCHEMA_TABLE_EXIST;
    }
    LOG_ERROR("Create table file failed. filename=%s, errmsg=%d:%s", path, errno, strerror(errno));
    return RC::IOERR_OPEN;
  }

  close(fd);

  // 创建文件
  const vector<FieldMeta> *trx_fields = db->trx_kit().trx_fields();
  if ((rc = table_meta_.init(table_id, name, trx_fields, attributes, primary_keys, storage_format, storage_engine)) !=
      RC::SUCCESS) {
    LOG_ERROR("Failed to init table meta. name:%s, ret:%d", name, rc);
    return rc;  // delete table file
  }

  fstream fs;
  fs.open(path, ios_base::out | ios_base::binary);
  if (!fs.is_open()) {
    LOG_ERROR("Failed to open file for write. file name=%s, errmsg=%s", path, strerror(errno));
    return RC::IOERR_OPEN;
  }

  // 记录元数据到文件中
  table_meta_.serialize(fs);
  fs.close();

  db_ = db;

  bool has_text_field = false;
  for (const auto &field : attributes) {
    if (field.type == AttrType::TEXTS) {
      has_text_field = true;
      break;
    }
  }
  if (has_text_field) {
    string text_file = table_text_file(base_dir, name);
    fd                    = ::open(text_file.c_str(), O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) {
      if (EEXIST == errno) {
        LOG_ERROR("Failed to create text data file, it has been created. %s, EEXIST, %s", text_file.c_str(), strerror(errno));
        return RC::SCHEMA_TABLE_EXIST;
      }
      LOG_ERROR("Create text data file failed. filename=%s, errmsg=%d:%s", text_file.c_str(), errno, strerror(errno));
      return RC::IOERR_OPEN;
    }
    close(fd);
  }

  bool has_vector = std::any_of(
      attributes.begin(), attributes.end(), [](AttrInfoSqlNode attr) { return attr.type == AttrType::VECTORS; });
  if (has_vector) {
    std::string vector_file = table_vector_data_file(base_dir, name);
    fd                      = ::open(vector_file.c_str(), O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) {
      if (EEXIST == errno) {
        LOG_ERROR("Failed to create vector data file, it has been created. %s, EEXIST, %s", vector_file.c_str(), strerror(errno));
        return RC::SCHEMA_TABLE_EXIST;
      }
      LOG_ERROR("Create vector data file failed. filename=%s, errmsg=%d:%s", vector_file.c_str(), errno, strerror(errno));
      return RC::IOERR_OPEN;
    }
    close(fd);
    // 向量 TODO
    vector_data_offset_ = 0;  
    // vector_data_manager_ = VectorDataManager::create(this);
  }


  string             data_file = table_data_file(base_dir, name);
  BufferPoolManager &bpm       = db->buffer_pool_manager();
  rc                           = bpm.create_file(data_file.c_str());
  if (rc != RC::SUCCESS) {
    LOG_ERROR("Failed to create disk buffer pool of data file. file name=%s", data_file.c_str());
    return rc;
  }

  // rc = init_record_handler(base_dir);
  // if (rc != RC::SUCCESS) {
  //   LOG_ERROR("Failed to create table %s due to init record handler failed.", data_file.c_str());
  //   // don't need to remove the data_file
  //   return rc;
  // }

  if (table_meta_.storage_engine() == StorageEngine::HEAP) {
    engine_ = make_unique<HeapTableEngine>(&table_meta_, db_, this);
  } else if (table_meta_.storage_engine() == StorageEngine::LSM) {
    engine_ = make_unique<LsmTableEngine>(&table_meta_, db_, this);
  } else {
    rc = RC::UNSUPPORTED;
    LOG_WARN("Unsupported storage engine type: %d", table_meta_.storage_engine());
    return rc;
  }
  rc = engine_->open();
  if (rc != RC::SUCCESS) {
    LOG_WARN("Failed to open table %s due to engine open failed.", data_file.c_str());
    return rc;
  }
  base_dir_ = base_dir;

  LOG_INFO("Successfully create table %s:%s", base_dir, name);
  return rc;
}

RC Table::open(Db *db, const char *meta_file, const char *base_dir)
{
  // 加载元数据文件
  fstream fs;
  string  meta_file_path = string(base_dir) + common::FILE_PATH_SPLIT_STR + meta_file;
  fs.open(meta_file_path, ios_base::in | ios_base::binary);
  if (!fs.is_open()) {
    LOG_ERROR("Failed to open meta file for read. file name=%s, errmsg=%s", meta_file_path.c_str(), strerror(errno));
    return RC::IOERR_OPEN;
  }
  if (table_meta_.deserialize(fs) < 0) {
    LOG_ERROR("Failed to deserialize table meta. file name=%s", meta_file_path.c_str());
    fs.close();
    return RC::INTERNAL;
  }
  fs.close();

  db_ = db;
  base_dir_ = base_dir;

  // // 加载数据文件
  // RC rc = init_record_handler(base_dir);
  // if (rc != RC::SUCCESS) {
  //   LOG_ERROR("Failed to open table %s due to init record handler failed.", base_dir);
  //   // don't need to remove the data_file
  //   return rc;
  // }
  RC rc = RC::SUCCESS;

  if (table_meta_.storage_engine() == StorageEngine::HEAP) {
    engine_ = make_unique<HeapTableEngine>(&table_meta_, db_, this);
  } else if (table_meta_.storage_engine() == StorageEngine::LSM) {
    engine_ = make_unique<LsmTableEngine>(&table_meta_, db_, this);
  } else {
    rc = RC::UNSUPPORTED;
    LOG_ERROR("Unsupported storage engine type: %d", table_meta_.storage_engine());
    return rc;
  }

  rc = engine_->open();
  if (rc != RC::SUCCESS) {
    LOG_ERROR("Failed to open table %s due to engine open failed.", base_dir);
    return rc;
  }

  return rc;
}

RC Table::insert_record(Record &record, vector<Value> &values) { return engine_->insert_record(record, values); }
RC Table::insert_record_without_index(Record &record, RID old,vector<Value> &values,pair<int,Value>& p,unordered_map<int,unordered_set<Value>>& unique_map) { return engine_->insert_record_without_index(record, old,values,p,unique_map); }

RC Table::update_record(
    const Record &old_record, Record &new_record, vector<Value> &left_values, vector<Value> &right_values)
{
  return engine_->update_record(old_record, new_record, left_values, right_values);
}

RC Table::visit_record(const RID &rid, function<bool(Record &)> visitor) { return engine_->visit_record(rid, visitor); }

RC Table::insert_record_with_trx(Record &record, Trx *trx) { return engine_->insert_record_with_trx(record, trx); }
RC Table::delete_record_with_trx(const Record &record, Trx *trx)
{
  return engine_->delete_record_with_trx(record, trx);
}

RC Table::update_record_with_trx(const Record &old_record, const Record &new_record, Trx *trx)
{
  return engine_->update_record_with_trx(old_record, new_record, trx);
}

RC Table::get_record(const RID &rid, Record &record) { return engine_->get_record(rid, record); }

const char *Table::name() const { return table_meta_.name(); }

const TableMeta &Table::table_meta() const { return table_meta_; }
RC               Table::modify_record(
    int value_num, const Value *values, vector<string> &attrs, Record &record, const Record &old_record)
{
  RC rc = RC::SUCCESS;
  // 检查字段类型是否一致
  // if(!old_record.is_owner()) {
  //   LOG_WARN("Old record must own the memory");
  //   return RC::INTERNAL;
  // }
  int   record_size = table_meta_.record_size();
  char *record_data = (char *)malloc(record_size);
  record.set_data(record_data, record_size);
  // memset(record_data, 0, record_size);
  memcpy(record_data, old_record.data(), record_size);
  // 复制所有字段的值
  // const int normal_field_start_index = table_meta_.sys_field_num();

  const FieldMeta *field  = table_meta_.field("null_bitmap");
  int              offset = field->offset();
  NullMap          null_map(*((int *)(record_data + offset)));

  for (int i = 0; i < value_num && OB_SUCC(rc); i++) {
    const FieldMeta *field = table_meta_.field(attrs[i].c_str());
    const Value     &value = values[i];

    null_map.set_not_null(field->field_id());
    if (value.attr_type() == AttrType::NULLS) {
      null_map.set_null(field->field_id());
      rc = set_value_to_record(record_data, value, field);
    } else if (field->type() != value.attr_type()) {
      Value real_value;
      rc = Value::cast_to(value, field->type(), real_value);
      if (OB_FAIL(rc)) {
        LOG_WARN("failed to cast value. table name:%s,field name:%s,value:%s ",
            table_meta_.name(), field->name(), value.to_string().c_str());
        break;
      }
      rc = set_value_to_record(record_data, real_value, field);
    } else {
      rc = set_value_to_record(record_data, value, field);
    }
    if (OB_FAIL(rc)) {
      LOG_WARN("failed to make record. table name:%s", table_meta_.name());
      free(record_data);
      return rc;
    }
  }
  memcpy(record_data + offset, null_map.data(), sizeof(int));
  record.set_data_owner(record_data, record_size);

  return rc;
}
RC Table::make_record(int value_num, const Value *values, vector<string> &attrs, Record &record)
{
  RC rc = RC::SUCCESS;
  int   record_size = table_meta_.record_size();
  char *record_data = (char *)malloc(record_size);
  memset(record_data, 0, record_size);
  NullMap null_map(0);
  vector<bool>mp(table_meta_.field_num(),true);
  for(int i=0;i<attrs.size();i++) {
    const FieldMeta *field = table_meta_.field(attrs[i].c_str());
    mp[field->field_id()]=false;
    const Value     &value = values[i];
    if (value.attr_type() == AttrType::NULLS) {
      // 如果是NULL类型，直接跳过
      if (!field->nullable()) {
        LOG_WARN("Field %s does not allow NULL values", field->name());
        free(record_data);
        return RC::INVALID_ARGUMENT;
      }
      null_map.set_null(field->field_id());
      continue;
    }
    if (field->type() != value.attr_type()) {
      Value real_value;
      rc = Value::cast_to(value, field->type(), real_value);
      if (OB_FAIL(rc)) {
        LOG_WARN("failed to cast value. table name:%s,field name:%s,value:%s ",
            table_meta_.name(), field->name(), value.to_string().c_str());
        break;
      }
      rc = set_value_to_record(record_data, real_value, field);
    } else {
      rc = set_value_to_record(record_data, value, field);
    }
    if (OB_FAIL(rc)) {
      LOG_WARN("failed to make record. table name:%s", table_meta_.name());
      free(record_data);
      return rc;
    }

  }
  for(int i=table_meta_.sys_field_num();i<table_meta_.field_num()-1;i++) {
    if(mp[i]) {
      const FieldMeta *field = table_meta_.field(i);
      if(!field->nullable()) {
        LOG_WARN("Field %s does not allow NULL values", field->name());
        free(record_data);
        return RC::INVALID_ARGUMENT;
      }
      null_map.set_null(field->field_id());
    }
  }
  Value null_value;
  null_value.set_int(null_map.bits());
  const FieldMeta *null_field = table_meta_.field(table_meta_.field_num() - 1);
  rc                          = set_value_to_record(record_data, null_value, null_field);
  if (OB_FAIL(rc)) {
    LOG_WARN("failed to set null bitmap. table name:%s", table_meta_.name());
    free(record_data);
    return rc;
  }
  record.set_data_owner(record_data, record_size);
  return RC::SUCCESS;

}
RC Table::make_record(int value_num, const Value *values, Record &record)
{
  RC rc = RC::SUCCESS;
  // 检查字段类型是否一致
  //+1 是因为需要包含null bitmap字段
  // 这里的value_num是用户传入的字段个数，不包含null bitmap字段
  if (value_num + table_meta_.sys_field_num() + 1 != table_meta_.field_num()) {
    LOG_WARN("Input values don't match the table's schema, table name:%s", table_meta_.name());
    return RC::SCHEMA_FIELD_MISSING;
  }

  const int normal_field_start_index = table_meta_.sys_field_num();
  // 复制所有字段的值
  int   record_size = table_meta_.record_size();
  char *record_data = (char *)malloc(record_size);
  memset(record_data, 0, record_size);
  NullMap null_map(0);
  for (int i = 0; i < value_num && OB_SUCC(rc); i++) {
    const FieldMeta *field = table_meta_.field(i + normal_field_start_index);
    const Value     &value = values[i];
    if (value.attr_type() == AttrType::NULLS) {
      // 如果是NULL类型，直接跳过
      if (!field->nullable()) {
        LOG_WARN("Field %s does not allow NULL values", field->name());
        free(record_data);
        return RC::INVALID_ARGUMENT;
      }
      null_map.set_null(field->field_id());
      continue;
    }
    if (field->type() != value.attr_type()) {
      Value real_value;
      rc = Value::cast_to(value, field->type(), real_value);
      if (OB_FAIL(rc)) {
        LOG_WARN("failed to cast value. table name:%s,field name:%s,value:%s ",
            table_meta_.name(), field->name(), value.to_string().c_str());
        break;
      }
      rc = set_value_to_record(record_data, real_value, field);
    } else {
      rc = set_value_to_record(record_data, value, field);
    }
  }
  if (OB_FAIL(rc)) {
    LOG_WARN("failed to make record. table name:%s", table_meta_.name());
    free(record_data);
    return rc;
  }
  Value null_value;
  null_value.set_int(null_map.bits());
  const FieldMeta *null_field = table_meta_.field(table_meta_.field_num() - 1);
  rc                          = set_value_to_record(record_data, null_value, null_field);
  if (OB_FAIL(rc)) {
    LOG_WARN("failed to set null bitmap. table name:%s", table_meta_.name());
    free(record_data);
    return rc;
  }

  record.set_data_owner(record_data, record_size);
  return RC::SUCCESS;
}
std::string Table::text_data_file() const { return table_text_file(base_dir_.c_str(), table_meta_.name()); }

std::string Table::vector_data_file() const { return table_vector_data_file(base_dir_.c_str(), table_meta_.name()); }

RC Table::load_text(TextData *data) const
{
  std::string text_file = text_data_file();
  int         fd        = ::open(text_file.c_str(), O_RDONLY);
  if (fd < 0) {
    LOG_WARN("failed to open table text data file %s: %s", text_file.c_str(), strerror(errno));
    return RC::IOERR_OPEN;
  }
  lseek(fd, data->offset, SEEK_SET);
  size_t offset = 0;
  auto   buffer = new char[data->len + 1];
  while (offset < data->len) {
    size_t readed = read(fd, buffer + offset, data->len - offset);
    if (readed < 0) {
      LOG_WARN("failed to read text data: %s", strerror(errno));
    }
    offset += readed;
  }
  close(fd);
  buffer[data->len] = '\0';
  data->str         = buffer;
  return RC::SUCCESS;
}

RC Table::dump_text(TextData *data) const
{
  // 在文件末尾追加写入 text
  std::string text_file = text_data_file();
  int         fd        = ::open(text_file.c_str(), O_RDWR);
  if (fd < 0) {
    LOG_WARN("failed to open table text data file %s: %s", text_file.c_str(), strerror(errno));
    return RC::IOERR_OPEN;
  }
  size_t end    = lseek(fd, 0, SEEK_END);
  size_t offset = 0;
  while (offset < data->len) {
    size_t writed = write(fd, data->str + offset, data->len - offset);
    if (writed < 0) {
      LOG_WARN("failed to write text data %s", strerror(errno));
      return RC::IOERR_WRITE;
    }
    offset += writed;
  }
  close(fd);
  data->offset = end;
  return RC::SUCCESS;
}
RC Table::dump_vector(VectorData *vd) const
{
  string vf = vector_data_file();
  FILE *file = fopen(vf.c_str(), "ab");
  if (!file) {
    LOG_ERROR("open vector file %s failed: %s", vf.c_str(), strerror(errno));
    return RC::IOERR_OPEN;
  }

  // 使用RAII确保文件关闭
  //std::unique_ptr<FILE, decltype(&fclose)> file_guard(file, &fclose);

  size_t dim = vd->dim;
  if (fwrite(&dim, sizeof(dim), 1, file) != 1) {
    LOG_ERROR("write dim failed: %s", strerror(errno));
    fclose(file);
    return RC::IOERR_WRITE;
  }

  if (fwrite(vd->vector, sizeof(float), dim, file) != dim) {
    LOG_ERROR("write vector data failed: %s", strerror(errno));
    fclose(file);
    return RC::IOERR_WRITE;
  }

  if (fflush(file) != 0) {
    LOG_ERROR("flush vector data failed: %s", strerror(errno));
    fclose(file);
    return RC::IOERR_WRITE;
  }
  fclose(file);
  return RC::SUCCESS;
}
RC Table::load_vector(VectorData *data) const
{
  std::string vector_file = vector_data_file();
  FILE *file = fopen(vector_file.c_str(), "rb");
  if (!file) {
    LOG_WARN("failed to open table vector data file %s: %s", vector_file.c_str(), strerror(errno));
    return RC::IOERR_OPEN;
  }

  // 使用RAII确保文件关闭
 // std::unique_ptr<FILE, decltype(&fclose)> file_guard(file, &fclose);

  // 定位到向量数据偏移位置
  if (fseek(file, data->offset, SEEK_SET) != 0) {
    LOG_WARN("failed to seek vector data at offset %zu: %s", data->offset, strerror(errno));
    fclose(file);
    return RC::IOERR_SEEK;
  }

  // 读取向量维度
  size_t dim = 0;
  if (fread(&dim, sizeof(dim), 1, file) != 1) {
    LOG_WARN("failed to read vector dimension: %s", strerror(errno));
    fclose(file);
    return RC::IOERR_READ;
  }

  // 验证维度一致性
  if (data->dim != 0 && data->dim != dim) {
    LOG_WARN("vector dimension mismatch: expected %zu, got %zu", data->dim, dim);
    fclose(file);
    return RC::INVALID_ARGUMENT;
  }

  data->dim = dim;

  // 分配内存存储向量数据
  // if (data->vector != nullptr) {
  //   delete[] reinterpret_cast<float*>(data->vector);
  // }
  //ASSERT(data->vector == nullptr, "%s","vector data pointer must be null before loading");
  data->vector = new float[dim];

  // 读取向量数据
  size_t total_read = 0;
  while (total_read < dim) {
    size_t read_count = fread(const_cast<float*>(data->vector) + total_read, 
                             sizeof(float), dim - total_read, file);
    if (read_count == 0) {
      if (feof(file)) {
        LOG_WARN("unexpected end of file while reading vector data");
        break;
      } else if (ferror(file)) {
        LOG_WARN("failed to read vector data: %s", strerror(errno));
        delete[] const_cast<float*>(data->vector);
        data->vector = nullptr;
        return RC::IOERR_READ;
      }
    }
    total_read += read_count;
  }
  fclose(file);
  // 检查是否读取完整
  if (total_read != dim) {
    LOG_WARN("incomplete vector data read: expected %zu floats, got %zu", dim, total_read);
    delete[] const_cast<float*>(data->vector);
    data->vector = nullptr;
    return RC::IOERR_READ;
  }

  return RC::SUCCESS;
}
RC Table::set_value_to_record(char *record_data, const Value &value, const FieldMeta *field)
{
  size_t copy_len = min(value.data_length(), field->len());
  if (field->type() == AttrType::TEXTS) {
    const auto text_data         = reinterpret_cast<const TextData *>(value.data());
    TextData   text_data_updated = *text_data;
    this->dump_text(&text_data_updated);  // 不能原地修改value 中的TextData.offset
    memcpy(record_data + field->offset(), &text_data_updated, copy_len);
  } else if (field->type() == AttrType::VECTORS) {
    // 向量 TODO vector data manager
    const auto *tmp = reinterpret_cast<const VectorData *>(value.data());
    if(tmp->dim != field->vec_dim()) {
      LOG_WARN("vector dimension mismatch: field dim=%zu, value dim=%zu", field->vec_dim(), tmp->dim);
      return RC::INVALID_ARGUMENT;
    }
    LOG_INFO("vd=%p, vd->dim=%zu, vd->vector=%p", tmp, tmp->dim, tmp->vector);
    auto* vd = const_cast<VectorData*>(tmp);
    RC rc = dump_vector(vd);
    if (rc != RC::SUCCESS) {
      LOG_WARN("dump vector data failed");
      return rc;
    }
    VectorData disk_vd;
    disk_vd.offset = vector_data_offset_;
    disk_vd.dim    = vd->dim;
    disk_vd.vector = nullptr;
    memcpy(record_data + field->offset(), &disk_vd, VectorData::field_size);
    vector_data_offset_ += sizeof(vd->dim) + sizeof(float)*vd->dim;
    return RC::SUCCESS;
    
  } else {
    if(value.attr_type() == AttrType::CHARS && copy_len < field->len())
      copy_len++;
    if(value.data() == nullptr) {
      // 如果是NULL值，直接设置为0
      memset(record_data + field->offset(), 0, field->len());
    } else {
      memcpy(record_data + field->offset(), value.data(), copy_len);
    }
  }
    
  return RC::SUCCESS;
}

RC Table::get_record_scanner(RecordScanner *&scanner, Trx *trx, ReadWriteMode mode)
{
  return engine_->get_record_scanner(scanner, trx, mode);
}

RC Table::get_chunk_scanner(ChunkFileScanner &scanner, Trx *trx, ReadWriteMode mode)
{
  return engine_->get_chunk_scanner(scanner, trx, mode);
}

RC Table::create_index(Trx *trx, const vector<const FieldMeta *> &field_metas, const char *index_name, bool is_unique)
{
  return engine_->create_index(trx, field_metas, index_name, is_unique);
}


RC Table::delete_record(const Record &record, vector<Value> &values) { return engine_->delete_record(record, values); }

Index *Table::find_index(const char *index_name) const { return engine_->find_index(index_name); }
Index *Table::find_index_by_field(const char *field_name) const { return engine_->find_index_by_field(field_name); }

RC Table::sync() { return engine_->sync(); }

RC Table::record2values(const Record &record, vector<Value> &values)
{
  return engine_->record_to_values(record, values);
}

RC Table::check_unique_index(vector<Record> &old_records, vector<Record> &new_records, int &nums,vector<bool>& undelete_flags)
{
  nums  = 0;
  RC rc = RC::SUCCESS;
  for (nums = 0; nums < old_records.size(); nums++) {
    for (Index *index : engine_->get_indexes()) {
      if (!index->index_meta().is_unique()) {
        continue;
      }
      vector<Value> left_values;
      rc = record2values(old_records[nums], left_values);
      if (rc != RC::SUCCESS) {
        abort();//不该发生
        LOG_WARN("failed to convert record to values. rc=%s", strrc(rc));
        return rc;
      }
     
      rc = index->delete_entry(old_records[nums].data(), &old_records[nums].rid(), left_values);
      if (rc != RC::SUCCESS) {
        //abort();//不该发生
        undelete_flags[nums]=true;
        LOG_WARN("failed to delete index entry. rc=%s", strrc(rc));
        //return rc;
      }

    }
  }


  for (nums=0;nums<old_records.size();nums++) {
    for (Index *index : engine_->get_indexes()) {
      if (!index->index_meta().is_unique()) {
        continue;
      }
      vector<Value> right_values;
      rc = record2values(new_records[nums], right_values);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to convert record to values. rc=%s", strrc(rc));
        return rc;
      }
      rc = index->insert_entry(new_records[nums].data(), &new_records[nums].rid(), right_values);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to insert index entry. rc=%s", strrc(rc));
        return rc;
      }

    }
  }
  
  
  
  return rc;
}
RC Table::rollback_unique_index(vector<Record> &old_records, vector<Record> &new_records, int nums,vector<bool>& undelete_flags) {
  int i =0;
  RC rc = RC::SUCCESS;
  for (i = nums; i >=0; i--) {
    for (Index *index : engine_->get_indexes()) {
      if (!index->index_meta().is_unique()) {
        continue;
      }
      vector<Value> right_values;
      rc = record2values(new_records[i], right_values);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to convert record to values. rc=%s", strrc(rc));
        return rc;
      }
      rc = index->delete_entry(new_records[i].data(), &new_records[i].rid(), right_values);
      if (rc != RC::SUCCESS) {
        LOG_WARN("failed to delete index entry. rc=%s", strrc(rc));
        return rc;
      }

    }
  }
  for (i=(int)old_records.size()-1;i>=0;i--) {
    if(undelete_flags[i]) {
      continue;
    }
    for (Index *index : engine_->get_indexes()) {
      if (!index->index_meta().is_unique()) {
        continue;
      }
      vector<Value> left_values;
      rc = record2values(old_records[i], left_values);
      if (rc != RC::SUCCESS) {
        abort();//不该发生
        LOG_WARN("failed to convert record to values. rc=%s", strrc(rc));
        return rc;
      }
     
      rc = index->insert_entry(old_records[i].data(), &old_records[i].rid(), left_values);
      if (rc != RC::SUCCESS) {
        abort();//不该发生
        LOG_WARN("failed to insert index entry. rc=%s", strrc(rc));
        return rc;
      }

    }
  }
  if(rc != RC::SUCCESS) {
    LOG_WARN("failed to rollback unique index. rc=%s", strrc(rc));
    abort();
  }
  return rc;
}