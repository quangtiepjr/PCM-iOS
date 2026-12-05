// Key Mapping Module — persistence. One JSON file per profile in
// %APPDATA%\easyMirror\keymaps (format: docs/INPUT_GUIDE.md §5).
#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <optional>

#include "core/KeyMap.h"

namespace pcm {

class KeyMapStore {
public:
    KeyMapStore();

    QString directory() const { return dir_; }
    QStringList names() const;
    std::optional<mapping::Profile> load(const QString& name) const;
    bool save(const mapping::Profile& p, QString* error = nullptr) const;
    bool remove(const QString& name) const;
    std::optional<mapping::Profile> importFile(const QString& path, QString* error = nullptr) const;
    bool exportFile(const mapping::Profile& p, const QString& path) const;
    // Copies the bundled game profiles; overwrite = restore the defaults.
    void installSamples(const QString& samplesDir, bool overwrite = false) const;
    QString samplesDir() const { return samplesDir_; }
    void setSamplesDir(const QString& d) { samplesDir_ = d; }

    static QJsonObject toJson(const mapping::Profile& p);
    static std::optional<mapping::Profile> fromJson(const QJsonObject& o, QString* error = nullptr);

private:
    QString pathFor(const QString& name) const;
    QString dir_;
    QString samplesDir_;
};

}  // namespace pcm
