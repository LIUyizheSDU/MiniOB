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
// Created by Soulter on 2024/11/5.
//

#include "storage/record/record_manager.h"
#include "storage/record/phy_op_record_scanner.h"
#include "storage/table/view.h"
#include "common/types.h"
#include "sql/parser/parse.h"
#include "sql/optimizer/logical_plan_generator.h"
#include "sql/optimizer/physical_plan_generator.h"

extern bool has_type(Expression* expr, ExprType type);
extern Expression* is_field_based(Expression* expr);

View::View(std::string view_name, std::vector<std::string> attrs_name, std::string view_definition, 
    int32_t view_id,Db* db)
    : view_name_(std::move(view_name)),
      view_definition_(std::move(view_definition)),
      attrs_name_(std::move(attrs_name)),
      view_id_(view_id),
      db_(db)
{
  set_view(true);
  init();
  // Initialize the physical operator for the view


}
// void View::init_table_meta(const vector<FieldMeta> &fields) {
//     std::vector<AttrInfoSqlNode> attr_infos;

//     size_t idx = 0;
//     for (const auto & field : fields) {
//         AttrInfoSqlNode attr_info;
//         attr_info.nullable = field.nullable();
//         if (attrs_name_.empty()) { 
//             attr_info.name = field.name();
//         } else attr_info.name = attrs_name_[idx];
//         attr_info.type = field.type();

//         attr_info.length = field.len();
//         attr_infos.push_back(attr_info);

//         // field name 不可能重复
//         if (attrs_name_.empty()) { 
//             field_base_table_name[field.name()] = field.table_name_;
//         } else {
//             attr_name_2_base_table_field_name[attrs_name_[idx]] = field.name();
//             field_base_table_name[attrs_name_[idx]] = field.table_name_;
//         }

//         idx += 1;
//     }
//     vector<string> empty_primary_keys;
//     table_meta_.init(view_id_, view_name_.c_str(), nullptr, attr_infos, empty_primary_keys, StorageFormat::ROW_FORMAT, StorageEngine::HEAP);
// }

RC View::init() {
    RC rc = RC::SUCCESS;
    ParsedSqlResult parse_result;
    parse(view_definition_.c_str(), &parse_result);
    if (parse_result.sql_nodes().empty()) {
        LOG_ERROR("Failed to parse view definition: %s", view_definition_.c_str());
        return RC::SYNTAX_ERROR;
    }
    ParsedSqlNode *sql_node = parse_result.sql_nodes().front().get();
    Stmt *stmt = nullptr;
    Stmt::create_stmt(db_, *sql_node, stmt);
    if (stmt == nullptr || stmt->type() != StmtType::SELECT) {
        LOG_ERROR("View definition is not a valid SELECT statement: %s", view_definition_.c_str());
        return RC::INVALID_ARGUMENT;
    }
    SelectStmt *select_stmt = static_cast<SelectStmt *>(stmt);
    base_tables_ = select_stmt->tables();
    vector<unique_ptr<Expression>>& select_exprs = select_stmt->query_expressions();
    vector<bool>field_nullable(select_exprs.size(), true);
    int idx=0;
    for(const auto& expr : select_exprs) {
        if(has_type(expr.get(),ExprType::AGGREGATION)) {
            has_aggregate_ = true;
        }
        Expression* field_expr = is_field_based(expr.get());
        if(field_expr) {
            std::string field_name = static_cast<FieldExpr*>(field_expr)->field().meta()->name();
            std::string base_table_name = static_cast<FieldExpr*>(field_expr)->field().table_name();
            if (attrs_name_.empty()) { 
                field_base_table_name[field_name] = base_table_name;
                attr_name_2_base_table_field_name[expr->name()] = field_name;
            } else {
                attr_name_2_base_table_field_name[attrs_name_[idx]] = field_name;
                field_base_table_name[attrs_name_[idx]] = base_table_name;
            }
            // 判断字段是否可为空
            field_nullable[idx] = static_cast<FieldExpr*>(field_expr)->field().meta()->nullable();

        } else {
            has_expr_ = true;
        }
        idx++;
    }
    std::vector<AttrInfoSqlNode> attr_infos;
    idx=0;
    for (const auto & expr : select_exprs) {
        AttrInfoSqlNode attr_info;
        if(attrs_name_.empty()) { 
            attr_info.name = expr->name();
        } else {
            attr_info.name = attrs_name_[idx];
        }
        attr_info.type = expr->value_type();
        attr_info.length = expr->value_length();
        attr_info.is_nullable = field_nullable[idx];
        attr_infos.push_back(attr_info);
        idx++;
    }
    vector<string> empty_primary_keys;
    rc = table_meta_.init(view_id_, view_name_.c_str(), nullptr, attr_infos, empty_primary_keys, StorageFormat::ROW_FORMAT, StorageEngine::HEAP);
    LogicalPlanGenerator logical_plan_generator;
    PhysicalPlanGenerator physical_plan_generator;
    unique_ptr<LogicalOperator> logical_operator;
    rc = logical_plan_generator.create(select_stmt, logical_operator);
    if (rc != RC::SUCCESS) {
        LOG_WARN("failed to create logical plan for view select statement. rc=%s", strrc(rc));
        return rc;
    }
    // TODO 传入session
    rc = physical_plan_generator.create(*logical_operator, operator_, nullptr);

    if (rc != RC::SUCCESS) {
        LOG_WARN("failed to create physical plan for view select statement. rc=%s", strrc(rc));
        return rc;
    }
    
    return rc;
}

RC View::get_record_scanner(RecordPhysicalOperatorScanner *&scanner, Trx *trx, ReadWriteMode mode) {
    RC rc = RC::SUCCESS;
    scanner = new RecordPhysicalOperatorScanner();
    scanner->set_oper(operator_.get());
    rc = scanner->open_scan(trx);
    if (rc != RC::SUCCESS) {
        LOG_WARN("View: failed to open operator: %s", strrc(rc));
        return rc;
    }
    return rc;
} 