#include "storage/record/record_manager.h"
#include "sql/operator/physical_operator.h"
#include "storage/record/record_scanner.h"

class PhysicalOperator;

class RecordPhysicalOperatorScanner : public RecordScanner
{
public:
RecordPhysicalOperatorScanner() = default;
  ~RecordPhysicalOperatorScanner() = default;
  RC open_scan() override {
    return RC::UNIMPLEMENTED;
  }
  RC open_scan(Trx *trx);
  RC close_scan() override;
  RC next(Record &record) override;
  RC next_tuple();

  void set_oper(PhysicalOperator *oper) { oper_ = oper; }

  Tuple *current_tuple() { return tuple; }
private:
  PhysicalOperator *oper_;
  Tuple *tuple;
};
