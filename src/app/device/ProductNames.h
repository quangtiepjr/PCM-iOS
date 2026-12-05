#pragma once

#include <QString>

namespace pcm {

// ProductType ("iPhone17,1") -> marketing name. Unknown types are returned as-is.
QString marketingName(const QString& productType);
// "USB-C" for iPhone 15 and later, otherwise "Lightning".
QString connectorFor(const QString& productType);

}  // namespace pcm
