#pragma once

#include "core/ServiceController.h"

namespace Service {
FolderAccess inspectPath(const QString &folder);
FolderAccess inspectTree(const QString &folder);
}
