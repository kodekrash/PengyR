#pragma once
#include <QMainWindow>
#include <QJsonObject>
#include <QJsonArray>
#include <QTimer>
#include "messagequeue.h"
#include <QPushButton>
#include <QDialog>
#include <QLabel>
#include <QPlainTextEdit>
#include <QTextOption>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QThread>
#include <QTabWidget>
#include <QMap>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>

class ChatHistoryWidget;
class ChatView;
class ChatInputWidget;
class ChatWorker;
class SettingsDialog;
class QStackedWidget;

/// Per-tab state for a single chat.
struct TabSession {
    QJsonObject chat;
    ChatView*   chatView = nullptr;
    ChatWorker* worker   = nullptr;
    QThread*    workerThread = nullptr;
    /// This tab's own composer. One per tab, not one for the window: a draft is
    /// part of the tab's context, so switching tabs must not carry a half-typed
    /// prompt across, and a background tab must be able to hold one.
    /// Owned by the composer stack; null only before setupUi() has run.
    ChatInputWidget* chatInput = nullptr;
    bool        toolsApprovedForSession = false; // Memory-only; never saved to chat/config.
    bool        thinking      = false;
    bool        toolRunning   = false;
    int         promptTokens     = 0;
    int         completionTokens = 0;
    /// Messages typed while this tab's turn was running. Memory only: a message
    /// that was never sent must not appear in chats.json as if it had been.
    MessageQueue queue;
};

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    void closeEvent(QCloseEvent* event) override;

#ifdef PENGY_UNIT_TEST
    // Test seams for the tab status dots. The dots are private state inside a
    // QTabBar, and the real path to them (a worker reporting a turn) needs an
    // endpoint -- so the tests drive the same three flags the dot is drawn
    // from, and read the pixmap the tab is actually showing.
    QTabWidget* testTabWidget() const { return m_tabWidget; }
    int testTabCount() const { return m_tabWidget->count(); }
    QPixmap testTabDot(int index) const;
    /// The composer belonging to a tab index, and the one currently on screen.
    ChatInputWidget* testComposerForTab(int index);
    ChatInputWidget* testVisibleComposer() const;
    /// Type into a tab's composer / read it back, without needing the tab to be
    /// active -- which is the whole point: a background tab keeps its draft.
    void testSetComposerText(int index, const QString& text);
    QString testComposerText(int index);
    void testCloseTab(int index);
    /// The pixmap the tab bar actually asks for on the *selected* tab. A QIcon
    /// built from a single pixmap gets Qt-generated variants, and the tab bar
    /// requests the Selected mode -- so reading only Normal/Off would pass while
    /// the dot on screen was tinted with the palette's highlight color.
    QPixmap testTabDotSelected(int index) const;
    void testSetTabState(int index, bool thinking, bool toolRunning);
    /// Add a real second tab. createNewChat() deliberately reuses an empty
    /// "New Chat" tab, so it cannot be used to grow the tab count.
    void testAddTab(const QString& title = QStringLiteral("Test Chat"));
    /// Change the dot style the way Settings does: through the sidebar, then
    /// redraw. Proves the tabs follow the sidebar rather than a private copy.
    void testSetDotStyle(const QString& style);
    QString testTabText(int index) const { return m_tabWidget->tabText(index); }
    QString testTabTooltip(int index) const { return m_tabWidget->tabToolTip(index); }
#endif

protected:
    // Window-wide drop target.  Qt hands a drag to the deepest widget that
    // accepts it, so the composer keeps priority and these are the fallback for
    // the rest of the window: the transcript, the sidebar, the tab bar, the
    // splitter gutters.  Every decision here is the composer's own rule.
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void createNewChat();
    void loadChat(const QString& chatId);
    void deleteChat(const QString& chatId);
    void sendMessage(const QString& text, const QStringList& images);
    void openSettings();
    void openTasks();
    void onWorkerEvent(const QString& eventJson);
    void onWorkerFinished();
    void onWorkerError(const QString& msg);
    void stopWorker();
    void redactLast();
    void pollToolConfirmation();
    void onModelChanged(const QString& model);
    void onEffortChanged(const QString& effort);
    void editChat(const QString& chatId);
    void onSearchHitSelected(const QString& chatId, const QList<int>& sources, const QStringList& terms);
    void bulkRenameChats(QWidget* parent);

private:
    // ── UI setup ──────────────────────────────────────────────────
    void setupUi();
    void applyTheme();
    void updateLlmClient();
    void loadChatList();
    void refreshModelCombo();
    QString modelForSession(TabSession* session) const;

    // ── Tab management ────────────────────────────────────────────
    TabSession* addTab(const QJsonObject& chat, bool switchTo = true);
    void closeTab(int index);
    void installTabCloseButton(int index);
    void onTabChanged(int index);
    TabSession* tabForChat(const QString& chatId);
    // ── Per-tab composer ──────────────────────────────────────────
    // The composer belongs to the tab, not the window: each tab holds its own
    // draft, attachments and drop target. The stack is what makes one visible.
    ChatInputWidget* composerFor(TabSession* session);
    void buildComposerFor(TabSession* session);
    void destroyComposerFor(TabSession* session);
    ChatInputWidget* activeComposer() const;
    TabSession* sessionForTabIndex(int index);
    void saveOpenTabs();
    void saveWindowGeometry();
    void updateTabTitle(TabSession* session);
    // Each tab's own status dot. See the block above tabStatusColor().
    QColor tabStatusColor(TabSession* session) const;
    QString tabStatusTooltip(TabSession* session) const;
    void refreshTabDot(TabSession* session);
    void refreshAllTabDots();
#ifdef PENGY_UNIT_TEST
    // The session behind a tab index. Private because it hands out a raw
    // TabSession, and only the test seams above have any business with one.
    TabSession* testSessionForTab(int index) const;
#endif
    void loadIntoNewTab(const QString& chatId);

    // ── Message helpers ───────────────────────────────────────────
    // Renders chat["messages"][index]; the index tags user/assistant
    // messages so a search hit can find them (ChatView::revealHits).
    void renderMessage(ChatView* view, const QJsonObject& msg, int index);
    static QJsonObject assistantDisplayMessage(const QJsonObject& msg);
    void processResponse(TabSession* session, const QJsonArray& apiMessages);
    // ── Message queue (typed while a turn runs) ───────────────────
    // sendMessage() queues instead of cancelling an in-flight turn; startTurn()
    // is the old sendMessage body and always begins a turn.
    void startTurn(TabSession* session, const QString& text, const QStringList& images);
    void enqueueForTurn(TabSession* session, const QString& text, const QStringList& images);
    void refreshQueueUi(TabSession* session);
    void releaseQueued(TabSession* session);
    void recallQueued(TabSession* session, int direction);
    bool sessionBusy(TabSession* session) const;
    void handleToolConfirm(TabSession* session, const QJsonObject& toolRequest);
    void handleFinalResponse(TabSession* session, const QJsonObject& response);
    void handleTurnError(TabSession* session, const QJsonObject& event);
    void handleQuestionRequest(TabSession* session);
    void updateQuickSettingsFor(TabSession* session);
    void applyBulkTitle(const QString& chatId, const QString& title);

    // ── Worker lifecycle ──────────────────────────────────────────
    void abandonWorkerFor(TabSession* session);
    void reapAbandonedWorkers();

    // Cached model list for the configured endpoint, kept so modelForSession can
    // fall back to a real model name when none is configured.
    QStringList m_cachedModels;

    int m_runtimeUiScale = 100;

    QJsonObject m_config;
    QJsonArray  m_chats;
    QString     m_activeChatId;

    ChatHistoryWidget* m_chatHistory;
    QTabWidget*        m_tabWidget;
    /// One ChatInputWidget per open tab, stacked in the input row. The visible
    /// page is the active tab's composer. The stack owns the widgets; a
    /// TabSession points at its own.
    QStackedWidget*    m_composerStack;
    /// The blank composer shown before any tab exists. Never used for input;
    /// it exists so the input row has something in it during construction.
    ChatInputWidget*   m_chatInput;
    QPushButton*       m_stopBtn;
    QPushButton*       m_redactBtn;

    // Tab state
    QMap<QString, TabSession> m_openTabs;
    QMap<ChatWorker*, QString> m_workerToChat;

    // Abandoned workers (threads still running, to be reaped later)
    struct AbandonedWorker {
        QThread*    thread;
        ChatWorker* worker;
    };
    QList<AbandonedWorker> m_abandonedWorkers;

    QTimer* m_confirmTimer = nullptr;
    bool    m_sudoDialogOpen = false;
    QDialog* m_sudoDialog = nullptr; // stack-owned by pollToolConfirmation()
    ChatWorker* m_sudoDialogWorker = nullptr;
    QDialog* m_questionDialog = nullptr; // stack-owned by handleQuestionRequest()
    ChatWorker* m_questionDialogWorker = nullptr;
};
