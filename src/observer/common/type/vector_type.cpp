#include "common/type/vector_type.h"
#include "common/value.h"
#include "common/log/log.h"
#include <sstream>
#include <iomanip>
#include <cstring>

/* ----------------  compare  ---------------- */
int VectorType::compare(const Value &left, const Value &right) const
{
  /* 处理NULL */
  if (right.attr_type() == AttrType::NULLS) {
    return left.attr_type() == AttrType::NULLS ? 0 : 1;
  }
  if (left.attr_type() == AttrType::NULLS) {
    return -1;
  }

  if (left.attr_type() != AttrType::VECTORS || right.attr_type() != AttrType::VECTORS) {
    return INT32_MAX;          // 不可比较
  }

  const VectorData &l = left.get_vector();
  const VectorData &r = right.get_vector();

  if (l.dim != r.dim || l.dim == 0 || !l.vector || !r.vector) {
    return INT32_MAX;          // 维度不同或空向量，不可比较
  }

  const float *lv = l.vector;
  const float *rv = r.vector;
  for (size_t i = 0; i < l.dim; ++i) {
    if (lv[i] != rv[i]) {
      return (lv[i] < rv[i]) ? -1 : 1;
    }
  }
  return 0; // 相等
}

/* ----------------  arithmetic  ---------------- */
RC VectorType::add(const Value &left_value, const Value &right_value, Value &result) const
{
  const VectorData &l = left_value.get_vector();
  const VectorData &r = right_value.get_vector();
  if (l.dim != r.dim || l.dim == 0 || !l.vector || !r.vector) {
    return RC::INVALID_ARGUMENT;
  }
  float *buf = new float[l.dim];
  for (size_t i = 0; i < l.dim; ++i) {
    buf[i] = l.vector[i] + r.vector[i];
  }
  VectorData vd{0, l.dim, buf};
  result.set_vector(vd, true); // 移交所有权
  return RC::SUCCESS;
}

RC VectorType::subtract(const Value &left_value, const Value &right_value, Value &result) const
{
  const VectorData &l = left_value.get_vector();
  const VectorData &r = right_value.get_vector();
  if (l.dim != r.dim || l.dim == 0 || !l.vector || !r.vector) {
    return RC::INVALID_ARGUMENT;
  }
  float *buf = new float[l.dim];
  for (size_t i = 0; i < l.dim; ++i) {
    buf[i] = l.vector[i] - r.vector[i];
  }
  VectorData vd{0, l.dim, buf};
  result.set_vector(vd, true);
  return RC::SUCCESS;
}

RC VectorType::multiply(const Value &left_value, const Value &right_value, Value &result) const
{
  const VectorData &l = left_value.get_vector();
  const VectorData &r = right_value.get_vector();
  if (l.dim != r.dim || l.dim == 0 || !l.vector || !r.vector) {
    return RC::INVALID_ARGUMENT;
  }
  float *buf = new float[l.dim];
  for (size_t i = 0; i < l.dim; ++i) {
    buf[i] = l.vector[i] * r.vector[i];
  }
  VectorData vd{0, l.dim, buf};
  result.set_vector(vd, true);
  return RC::SUCCESS;
}

/* ----------------  类型转换  ---------------- */
RC VectorType::cast_to(const Value &src, AttrType to_type, Value &dst) const
{
  LOG_WARN("try String cast to VectorType");
  if (to_type != AttrType::VECTORS) {
    return RC::UNIMPLEMENTED;          
  }
  if (src.attr_type() == AttrType::CHARS || src.attr_type() == AttrType::TEXTS) {
    dst.set_vector(src.get_string().c_str());   // 复用 Value::set_vector(const char*)
    return RC::SUCCESS;
  }
  return RC::UNIMPLEMENTED;
}

/* ----------------  to_string  ---------------- */
RC VectorType::to_string(const Value &val, string &result) const
{
  if (val.attr_type() != AttrType::VECTORS) {
    LOG_WARN("VectorType::to_string input type mismatch");
    return RC::INVALID_ARGUMENT;
  }

  const VectorData &vd = val.get_vector();
  if (vd.dim == 0 || vd.vector == nullptr) {
    result = "[]";
    return RC::SUCCESS;
  }

  std::ostringstream oss;
  oss << std::fixed << std::setprecision(5);
  oss << '[';
  for (size_t i = 0; i < vd.dim; ++i) {
    oss << vd.vector[i];
    std::string tmp = oss.str();
    tmp.erase(tmp.find_last_not_of('0') + 1);
    if (!tmp.empty() && tmp.back() == '.') tmp.pop_back();
    oss.str("");
    oss.clear();
    oss << tmp;
    if (i + 1 < vd.dim) oss << ", ";
  }
  oss << ']';
  result = oss.str();
  return RC::SUCCESS;
}