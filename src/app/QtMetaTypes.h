// Single place for Q_DECLARE_METATYPE of core types used in signals/slots.
// Every header whose signals or slots carry these types must include this
// file *before* its class definition: moc output for all classes is compiled
// together, and QMetaTypeId<T> may only be specialised before first use.
#pragma once

#include <QMetaType>

#include "core/ControlTypes.h"
#include "core/PcmProtocol.h"

Q_DECLARE_METATYPE(pcm::control::NormPoint)
Q_DECLARE_METATYPE(pcm::control::BackendState)
Q_DECLARE_METATYPE(pcm::proto::Hello)
Q_DECLARE_METATYPE(pcm::proto::VideoConfig)
