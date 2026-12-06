#pragma once
#include <QString>
#include <QList>
#include <functional>

// Arento OS Plug-in Extension API for Search Providers, Explorer Context Actions & Quick Settings Tiles
namespace ArentoPlugin {

struct SearchResult {
    QString id;
    QString title;
    QString subtitle;
    std::function<void()> onActivate;
};

struct SearchProvider {
    QString id;
    QString name;
    std::function<QList<SearchResult>(const QString &query)> queryFn;
};

struct ExplorerContextAction {
    QString id;
    QString label;
    QString mimePrefix; // empty = all files/dirs, e.g. "image/" or "text/"
    std::function<void(const QString &filePath)> onTrigger;
};

struct QuickTile {
    QString id;
    QString label;
    std::function<bool()> isActiveFn;
    std::function<void(bool)> onToggle;
};

class Registry
{
public:
    static Registry &instance()
    {
        static Registry reg;
        return reg;
    }

    void registerSearchProvider(const SearchProvider &p)
    {
        unregisterSearchProvider(p.id);
        m_searchProviders.append(p);
    }

    void unregisterSearchProvider(const QString &id)
    {
        for (int i = m_searchProviders.size() - 1; i >= 0; --i) {
            if (m_searchProviders[i].id == id)
                m_searchProviders.removeAt(i);
        }
    }

    QList<SearchResult> querySearch(const QString &q, int maxPerProvider = 5) const
    {
        QList<SearchResult> out;
        for (const auto &p : m_searchProviders) {
            if (!p.queryFn) continue;
            auto res = p.queryFn(q);
            if (res.size() > maxPerProvider)
                res = res.mid(0, maxPerProvider);
            out.append(res);
        }
        return out;
    }

    void registerExplorerAction(const ExplorerContextAction &a)
    {
        m_explorerActions.append(a);
    }

    QList<ExplorerContextAction> explorerActions() const { return m_explorerActions; }

    void registerQuickTile(const QuickTile &t)
    {
        m_quickTiles.append(t);
    }

    QList<QuickTile> quickTiles() const { return m_quickTiles; }

    void clearForTests()
    {
        m_searchProviders.clear();
        m_explorerActions.clear();
        m_quickTiles.clear();
    }

private:
    Registry() = default;
    QList<SearchProvider> m_searchProviders;
    QList<ExplorerContextAction> m_explorerActions;
    QList<QuickTile> m_quickTiles;
};

} // namespace ArentoPlugin
