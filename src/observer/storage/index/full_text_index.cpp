#include "storage/index/full_text_index.h"
#include "sql/parser/parse_defs.h"
#include "storage/tokenizer/jieba_tokenizer.h"
#include <fstream>

const static Json::StaticString N_DOCS("total_docs");
const static Json::StaticString AVG_DL("avgdl");
const static Json::StaticString TERMS("terms");
const static Json::StaticString TF("tf");
const static Json::StaticString DOC_LEN("doc_len");

RC FullTextIndex::create(
    Table *table, const char *file_name, const IndexMeta &index_meta, const vector<const FieldMeta *> &field_meta)
{
    if (inited_) {
        LOG_WARN("Failed to create index due to the index has been created before. file_name:%s, index:%s, field:%s",
            file_name, index_meta.name(), index_meta.all_field_names().c_str());
        return RC::RECORD_OPENNED;
    }
    if (field_meta.size() != 1) {
        LOG_WARN("FullTextIndex only supports single field index. index:%s, field_count:%zu",
            index_meta.name(), field_meta.size());
        return RC::INVALID_ARGUMENT;
    }
    Index::init(index_meta, field_meta);
    table_     = table;
    //tokenizer_ = std::shared_ptr<Tokenizer>(new JiebaTokenizer());
    inited_    = true;
    path       = string(file_name);

    // Initialize JSON root
    root[N_DOCS] = 0;
    root[AVG_DL] = 0.0;                         // 平均文档长度，初始为0.0
    
    // 初始化 terms 为一个空的字典对象
    root[TERMS] = Json::objectValue;

    return write_to_file();  // 创建后立即写入文件
}

RC FullTextIndex::open(
    Table *table, const char *file_name, const IndexMeta &index_meta, const vector<const FieldMeta *> &field_metas)
{
    if (inited_) {
        LOG_WARN("Failed to open index due to the index has been initedd before. file_name:%s, index:%s, field:%s",
            file_name, index_meta.name(), index_meta.all_field_names().c_str());
        return RC::RECORD_OPENNED;
    }

    Index::init(index_meta, field_metas);
    table_     = table;
    //tokenizer_ = std::shared_ptr<Tokenizer>(new JiebaTokenizer());
    inited_    = true;
    path       = string(file_name);

    return read_from_file();
}

RC FullTextIndex::write_to_file()
{
    if (path.empty()) {
        LOG_ERROR("File path is empty, cannot write index data");
        return RC::INVALID_ARGUMENT;
    }

    std::ofstream file(path);
    if (!file.is_open()) {
        LOG_ERROR("Failed to open file for writing: %s", path.c_str());
        return RC::IOERR_ACCESS;
    }

    try {
        Json::StreamWriterBuilder writer_builder;
        // 设置格式化选项，便于阅读和调试
        writer_builder["indentation"] = "  ";
        writer_builder["commentStyle"] = "None";
        writer_builder["enableYAMLCompatibility"] = false;
        
        std::unique_ptr<Json::StreamWriter> writer(writer_builder.newStreamWriter());
        writer->write(root, &file);
        
        file.close();
        
        LOG_DEBUG("Successfully wrote full text index to file: %s", path.c_str());
        return RC::SUCCESS;
        
    } catch (const std::exception &e) {
        LOG_ERROR("Exception occurred while writing index file %s: %s", path.c_str(), e.what());
        file.close();
        return RC::IOERR_ACCESS;
    }
}

RC FullTextIndex::read_from_file()
{
    if (path.empty()) {
        LOG_ERROR("File path is empty, cannot read index data");
        return RC::INVALID_ARGUMENT;
    }

    std::ifstream file(path);
    if (!file.is_open()) {
        LOG_WARN("Index file does not exist, creating new index: %s", path.c_str());
        // 文件不存在，初始化一个空的索引结构
        root[N_DOCS] = 0;
        root[AVG_DL] = 0.0;
        root[TERMS] = Json::objectValue;
        return write_to_file();  // 创建新文件
    }

    try {
        Json::CharReaderBuilder reader_builder;
        reader_builder["collectComments"] = false;
        
        JSONCPP_STRING errors;
        bool success = Json::parseFromStream(reader_builder, file, &root, &errors);
        file.close();
        
        if (!success) {
            LOG_ERROR("Failed to parse index file %s: %s", path.c_str(), errors.c_str());
            return RC::IOERR_ACCESS;
        }
        
        // 验证必要的字段是否存在
        if (!root.isMember(N_DOCS) || !root.isMember(AVG_DL) || !root.isMember(TERMS)) {
            LOG_ERROR("Index file %s is missing required fields", path.c_str());
            return RC::SCHEMA_FIELD_MISSING;
        }
        
        // 验证字段类型
        if (!root[N_DOCS].isInt() || !root[AVG_DL].isDouble() || !root[TERMS].isObject()) {
            LOG_ERROR("Index file %s has invalid field types", path.c_str());
            return RC::INVALID_ARGUMENT;
        }
        
        LOG_DEBUG("Successfully loaded full text index from file: %s", path.c_str());
        LOG_DEBUG("Total docs: %d, Avg doc length: %.2f", 
                 root[N_DOCS].asInt(), root[AVG_DL].asDouble());
        
        return RC::SUCCESS;
        
    } catch (const std::exception &e) {
        LOG_ERROR("Exception occurred while reading index file %s: %s", path.c_str(), e.what());
        file.close();
        return RC::IOERR_ACCESS;
    }
}

// 可选：添加一个同步方法，在修改索引后自动保存
RC FullTextIndex::sync()
{
    return write_to_file();
}

RC FullTextIndex::insert_entry(const char *record, const RID *rid, vector<Value> &values)
{
    RC rc = RC::SUCCESS;
    if (tokenizer_ == nullptr) {
        tokenizer_ = std::shared_ptr<Tokenizer>(new JiebaTokenizer());
    }

    for(size_t i = 0; i < field_metas_.size(); i++) {
      field_metas_[i] = table_->table_meta().field(index_meta_.field_names()[i].c_str());
    }
    const FieldMeta *field_meta = field_metas_[0];
    int offset = field_meta->offset();
    int length = strlen(record + offset);
    std::string text(record + offset, length);
    vector<std::string> tokens;
    rc =  tokenizer_->cut(text, tokens);
    if (rc != RC::SUCCESS) {
        LOG_ERROR("Tokenization failed for record at RID %s", rid->to_string().c_str());
        return rc;
    }

    // 获取文档ID（使用RID作为唯一标识）
    std::hash<std::string>hf;
    std::string doc_id = std::to_string(hf(text));
    int doc_length = tokens.size();  // 文档长度就是token的数量
    
    // 统计每个token的词频
    std::unordered_map<std::string, int> term_freq;
    for (const auto& token : tokens) {
        term_freq[token]++;
    }
    
    // 更新terms字典
    Json::Value& terms = root[TERMS];
    for (const auto& [term, freq] : term_freq) {
        // 如果term不存在，先创建
        if (!terms.isMember(term)) {
            terms[term] = Json::objectValue;
        }
        
        // 创建或更新文档信息
        Json::Value doc_info;
        doc_info[TF] = freq;
        doc_info[DOC_LEN] = doc_length;
        terms[term][doc_id] = doc_info;
    }
    
    // 更新全局统计信息
    int old_total_docs = root[N_DOCS].asInt();
    double old_avg_dl = root[AVG_DL].asDouble();
    
    root[N_DOCS] = old_total_docs + 1;
    
    // 重新计算平均文档长度
    if (old_total_docs == 0) {
        root[AVG_DL] = doc_length;
    } else {
        double total_length = old_avg_dl * old_total_docs + doc_length;
        root[AVG_DL] = total_length / (old_total_docs + 1);
    }
    
    LOG_DEBUG("Inserted document %s with %d tokens, %d unique terms", 
              doc_id.c_str(), doc_length, term_freq.size());
    
    // 写入文件保存更改
    return write_to_file();
}

RC FullTextIndex::delete_entry(const char *record, const RID *rid, vector<Value> &values)
{
    RC rc = RC::SUCCESS;
    if (tokenizer_ == nullptr) {
        tokenizer_ = std::shared_ptr<Tokenizer>(new JiebaTokenizer());
    }
    for(size_t i = 0; i < field_metas_.size(); i++) {
      field_metas_[i] = table_->table_meta().field(index_meta_.field_names()[i].c_str());
    }
    const FieldMeta *field_meta = field_metas_[0];
    int offset = field_meta->offset();
    int length = field_meta->len();
    std::string text(record + offset, length);
    vector<std::string> tokens;
    rc =  tokenizer_->cut(text, tokens);
    if (rc != RC::SUCCESS) {
        LOG_ERROR("Tokenization failed for record at RID %s", rid->to_string().c_str());
        return rc;
    }

    // 获取文档ID
    std::hash<std::string>hf;
    std::string doc_id = std::to_string(hf(text));
    int doc_length = tokens.size();
    
    // 统计要删除的token（用于验证）
    std::unordered_map<std::string, int> term_freq;
    for (const auto& token : tokens) {
        term_freq[token]++;
    }
    
    // 从terms字典中删除该文档的所有条目
    Json::Value& terms = root[TERMS];
    std::vector<std::string> empty_terms;  // 记录删除后为空的terms
    
    for (const auto& term : term_freq) {
        const std::string& term_str = term.first;
        
        if (terms.isMember(term_str) && terms[term_str].isMember(doc_id)) {
            // 删除该文档在该term中的记录
            terms[term_str].removeMember(doc_id);
            
            // 如果该term没有其他文档了，标记为待删除
            if (terms[term_str].empty()) {
                empty_terms.push_back(term_str);
            }
        }
    }
    
    // 清理空的terms
    for (const auto& empty_term : empty_terms) {
        terms.removeMember(empty_term);
    }
    
    // 更新全局统计信息
    int old_total_docs = root[N_DOCS].asInt();
    double old_avg_dl = root[AVG_DL].asDouble();
    
    if (old_total_docs <= 1) {
        // 如果是最后一个文档，重置统计信息
        root[N_DOCS] = 0;
        root[AVG_DL] = 0.0;
    } else {
        root[N_DOCS] = old_total_docs - 1;
        
        // 重新计算平均文档长度
        double total_length = old_avg_dl * old_total_docs - doc_length;
        root[AVG_DL] = total_length / (old_total_docs - 1);
    }
    
    LOG_DEBUG("Deleted document %s, removed from %d terms", 
              doc_id.c_str(), term_freq.size());
    
    // 写入文件保存更改
    return write_to_file();
}


RC FullTextIndex::calc_bm25_score(const std::string &text,  std::string &query, double &score)
{
    RC rc = RC::SUCCESS;
    std::hash<std::string> hf;
    std::string doc_id = std::to_string(hf(text));
     if (tokenizer_ == nullptr) {
        tokenizer_ = std::shared_ptr<Tokenizer>(new JiebaTokenizer());
    }
    
    // 对查询进行分词
    std::vector<std::string> query_tokens;

    rc = tokenizer_->cut(query, query_tokens);
    if (rc != RC::SUCCESS) {
        LOG_ERROR("Failed to tokenize query: %s", query.c_str());
        return rc;
    }
    
    // 获取全局统计信息
    int total_docs = root[N_DOCS].asInt();
    double avg_doc_length = root[AVG_DL].asDouble();
    
    // 如果索引为空或查询为空，返回0分
    if (total_docs == 0 || query_tokens.empty()) {
        score = 0.0;
        return RC::SUCCESS;
    }
    
    // 获取文档长度（从索引中任意一个包含该文档的词项中获取）
    int doc_length = -1;
    const Json::Value& terms = root[TERMS];
    for (const auto& term_name : terms.getMemberNames()) {
        if (terms[term_name].isMember(doc_id)) {
            doc_length = terms[term_name][doc_id][DOC_LEN].asInt();
            break;
        }
    }
    
    // 如果找不到文档，返回错误
    if (doc_length == -1) {
        LOG_ERROR("Document not found in index: %s", doc_id.c_str());
        return RC::RECORD_NOT_EXIST;
    }
    
    // BM25参数（可配置）
    const double k1 = 1.5;  // 词频饱和参数，通常1.2-2.0
    const double b = 0.75;  // 长度归一化参数，通常0.75
    const double epsilon = 0.25;  // epsilon参数，用于处理负IDF
    
    // 预计算所有查询词项的IDF，并处理负IDF值
    std::unordered_map<std::string, double> term_idfs;
    double idf_sum = 0.0;
    std::vector<std::string> negative_idf_terms;
    
    for (const auto& term : query_tokens) {
        // 检查词项是否在索引中
        if (!terms.isMember(term)) {
            continue;  // 词项不在索引中，跳过
        }
        
        const Json::Value& term_info = terms[term];
        int doc_freq = term_info.size();
        
        // 计算IDF（逆文档频率）
        double idf = std::log((total_docs - doc_freq + 0.5) / (doc_freq + 0.5));
        term_idfs[term] = idf;
        idf_sum += idf;
        
        // 记录负IDF的词项
        if (idf < 0) {
            negative_idf_terms.push_back(term);
        }
    }
    
    // 计算平均IDF
    double average_idf = term_idfs.empty() ? 0.0 : idf_sum / term_idfs.size();
    double eps = epsilon * average_idf;
    
    // 对负IDF的词项设置epsilon值
    for (const auto& term : negative_idf_terms) {
        term_idfs[term] = eps;
    }
    
    double bm25_score = 0.0;
    
    // 对查询中的每个词项计算BM25贡献
    for (const auto& term : query_tokens) {
        // 如果词项不在索引中或IDF映射中，跳过
        if (!terms.isMember(term) || term_idfs.find(term) == term_idfs.end()) {
            continue;
        }
        
        const Json::Value& term_info = terms[term];
        
        // 检查文档是否包含该词项
        if (!term_info.isMember(doc_id)) {
            continue;  // 文档不包含该词项，跳过
        }
        
        // 获取词频
        int term_freq = term_info[doc_id][TF].asInt();
        
        // 获取处理后的IDF值
        double idf = term_idfs[term];
        
        // 计算TF归一化部分
        double tf_numerator = term_freq * (k1 + 1);
        double tf_denominator = term_freq + k1 * (1 - b + b * (doc_length / avg_doc_length));
        double tf_normalized = tf_numerator / tf_denominator;
        
        // 累加该词项的BM25贡献
        bm25_score += idf * tf_normalized;
    }
    
    score = bm25_score;
    
    LOG_DEBUG("BM25 score for document %s (length: %d) against query '%s': %.6f", 
              doc_id.c_str(), doc_length, query.c_str(), score);
    
    return RC::SUCCESS;
}