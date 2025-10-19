
// #include <limits.h>
// #include <string.h>

// #include "common/defs.h"
// #include "common/lang/string.h"
// #include "common/lang/span.h"
// #include "common/lang/algorithm.h"
// #include "common/log/log.h"
// #include "common/global_context.h"
// #include "storage/db/db.h"
// #include "storage/buffer/disk_buffer_pool.h"
// #include "storage/common/condition_filter.h"
// #include "storage/common/meta_util.h"
// #include "storage/index/bplus_tree_index.h"
// #include "storage/index/index.h"
// #include "storage/record/record_manager.h"
// #include "storage/table/table.h"
// #include "storage/trx/trx.h"
// #include "storage/record/heap_record_scanner.h"
// #include "storage/record/lsm_record_scanner.h"
// #include "storage/table/heap_table_engine.h"
// #include "storage/table/lsm_table_engine.h"
// #include "table.h"
// #include "common/null_map.h"
// #include "storage/table/view.h"
// #include "json/json.h"

// static const Json::StaticString VIEW_NAME("view_name");
// static const Json::StaticString VIEW_CAN_UPDATE("can_update");
// static const Json::StaticString VIEW_SQL_STR("sql_str");


// RC View::create(Db *db, const char *path, const char *name, const char *base_dir, std::string sql)
// {

//     if (common::is_blank(name)) {
//         LOG_WARN("Name cannot be empty");
//         return RC::INVALID_ARGUMENT;
//     }
//     LOG_INFO("Begin to create table %s:%s", base_dir, name);
//     RC rc = RC::SUCCESS;
//     // 使用 table_name.table记录一个表的元数据
//     // 判断表文件是否已经存在
//     int fd = ::open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
//     if (fd < 0) {
//         if (EEXIST == errno) {
//         LOG_ERROR("Failed to create table file, it has been created. %s, EEXIST, %s", path, strerror(errno));
//         return RC::SCHEMA_TABLE_EXIST;
//         }
//         LOG_ERROR("Create table file failed. filename=%s, errmsg=%d:%s", path, errno, strerror(errno));
//         return RC::IOERR_OPEN;
//     }

//     close(fd);

//     fstream fs;
//     fs.open(path, ios_base::out | ios_base::binary);
//     if (!fs.is_open()) {
//         LOG_ERROR("Failed to open file for write. file name=%s, errmsg=%s", path, strerror(errno));
//         return RC::IOERR_OPEN;
//     }

//     return RC::SUCCESS;
// }