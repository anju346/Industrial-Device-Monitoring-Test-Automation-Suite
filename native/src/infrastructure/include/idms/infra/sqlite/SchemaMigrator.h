#ifndef IDMS_INFRA_SCHEMA_MIGRATOR_H_
#define IDMS_INFRA_SCHEMA_MIGRATOR_H_

#include "idms/core/Error.h"
#include "idms/infra/sqlite/SqliteDb.h"

namespace idms {
namespace infra {

class SchemaMigrator {
public:
    static idms::core::Result<int> ApplyMigrations(SqliteDatabase& db);
    static idms::core::Result<void> SeedDefaultMetadata(SqliteDatabase& db);
};

}  // namespace infra
}  // namespace idms

#endif  // IDMS_INFRA_SCHEMA_MIGRATOR_H_
