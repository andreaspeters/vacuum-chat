#ifndef MATRIXRELATIONTARGETBATCH_H
#define MATRIXRELATIONTARGETBATCH_H

#include <QChar>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

struct MatrixRelationTargetUpdate
{
    QString roomId;
    QString targetEventId;
    // dependency key (edit_event_ids, reaction_event_ids, ...) -> source events
    QMap<QString, QStringList> dependencies;
};

// Collects relation dependencies for one write batch. Keeping one entry per
// (room, target) lets a batch apply one SELECT/UPDATE per target instead of
// two statements per reaction/edit. Processing happens at flush time so a
// target inserted later in the same batch is still visible.
class MatrixRelationTargetBatch
{
public:
    void add(const QString &roomId, const QString &targetEventId,
             const QString &dependencyKey, const QString &eventId)
    {
        if (roomId.isEmpty() || targetEventId.isEmpty() ||
                dependencyKey.isEmpty() || eventId.isEmpty())
            return;
        MatrixRelationTargetUpdate &target = FTargets[key(roomId, targetEventId)];
        if (target.roomId.isEmpty()) {
            target.roomId = roomId;
            target.targetEventId = targetEventId;
        }
        QStringList &eventIds = target.dependencies[dependencyKey];
        if (!eventIds.contains(eventId))
            eventIds.append(eventId);
    }

    bool isEmpty() const { return FTargets.isEmpty(); }
    void clear() { FTargets.clear(); }
    QList<MatrixRelationTargetUpdate> entries() const { return FTargets.values(); }

private:
    static QString key(const QString &roomId, const QString &targetEventId)
    {
        return roomId + QChar(0x1f) + targetEventId;
    }

    QMap<QString, MatrixRelationTargetUpdate> FTargets;
};

#endif // MATRIXRELATIONTARGETBATCH_H
