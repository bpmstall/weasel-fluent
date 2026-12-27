#include "rime_engine.h"
#include "rime_paths.h"

#include <QDir>
#include <QScopeGuard>
#include <QFileInfo>
#include <QStringList>
#include <utility>

namespace {
bool isUnderAppData(const QString& cleanedAbsPath) {
    const QString appData = qEnvironmentVariable("APPDATA");
    if (appData.isEmpty() || !QDir::isAbsolutePath(appData)) {
        return false;
    }
    const QString base = QDir::cleanPath(QDir::fromNativeSeparators(appData));
    const QString prefix = base.endsWith(QLatin1Char('/')) ? base : (base + QLatin1Char('/'));
    return cleanedAbsPath.startsWith(prefix, Qt::CaseInsensitive);
}

bool containsSchemaId(const QVector<RimeEngine::Schema>& schemas, const QString& id) {
    for (const auto& schema : schemas) {
        if (schema.id == id) {
            return true;
        }
    }
    return false;
}

bool schemaListsEqual(const QVector<RimeEngine::Schema>& a,
                      const QVector<RimeEngine::Schema>& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (qsizetype i = 0; i < a.size(); ++i) {
        if (a[i].id != b[i].id || a[i].name != b[i].name) {
            return false;
        }
    }
    return true;
}
} // namespace

RimeEngine::RimeEngine(QObject* parent) : QObject(parent) {
}

RimeEngine::~RimeEngine() {
    shutdown(true);
}

void RimeEngine::resetApi() {
    m_fnSetup = nullptr;
    m_fnInitialize = nullptr;
    m_fnFinalize = nullptr;
    m_fnStartMaintenance = nullptr;
    m_fnJoinMaintenanceThread = nullptr;
    m_fnCreateSession = nullptr;
    m_fnDestroySession = nullptr;
    m_fnProcessKey = nullptr;
    m_fnGetContext = nullptr;
    m_fnFreeContext = nullptr;
    m_fnGetCommit = nullptr;
    m_fnFreeCommit = nullptr;
    m_fnSelectCandidate = nullptr;
    m_fnCandidateListBegin = nullptr;
    m_fnCandidateListNext = nullptr;
    m_fnCandidateListEnd = nullptr;
    m_fnClearComposition = nullptr;
    m_fnDeployWorkspace = nullptr;
    m_fnGetOption = nullptr;
    m_fnSetOption = nullptr;
    m_fnGetSchemaList = nullptr;
    m_fnFreeSchemaList = nullptr;
    m_fnGetCurrentSchema = nullptr;
    m_fnSelectSchema = nullptr;
}

void RimeEngine::shutdown(bool clearError) {
    if (m_rimeInitialized && m_fnJoinMaintenanceThread) {
        m_fnJoinMaintenanceThread();
    }
    if (m_sessionId && m_fnDestroySession) {
        m_fnDestroySession(m_sessionId);
    }
    m_sessionId = 0;
    if (m_rimeInitialized && m_fnFinalize) {
        m_fnFinalize();
    }
    m_rimeInitialized = false;
    m_isLoaded = false;
    m_demoMode = false;
    resetApi();
    if (m_lib.isLoaded()) {
        m_lib.unload();
    }
    m_sharedDirBytes.clear();
    m_userDirBytes.clear();
    m_appNameBytes.clear();
    m_sharedDirectory.clear();
    m_userDirectory.clear();
    m_schemas.clear();
    m_currentSchema.clear();
    m_simInput.clear();
    m_simHighlight = 0;
    if (clearError) {
        m_errorString.clear();
    }
}

void RimeEngine::setDemoMode(bool enabled) {
    if (enabled == m_demoMode && (!enabled || !m_isLoaded)) {
        return;
    }
    if (enabled) {
        const QString demoId = QStringLiteral("demo");
        const bool hadChange = (m_currentSchema != demoId) ||
                               (m_schemas.size() != 1) ||
                               (m_schemas.first().id != demoId);
        shutdown(true);
        m_demoMode = true;
        m_schemas = {{demoId, QStringLiteral("Demo")}};
        m_currentSchema = demoId;
        if (hadChange) {
            emit schemaChanged();
        }
        updateState();
    } else {
        const bool hadChange = !m_schemas.isEmpty() || !m_currentSchema.isEmpty();
        m_demoMode = false;
        m_schemas.clear();
        m_currentSchema.clear();
        m_simInput.clear();
        m_simHighlight = 0;
        if (hadChange) {
            emit schemaChanged();
        }
        updateState();
    }
}

bool RimeEngine::initialize(const QString& dllPath,
                            const QString& sharedDir,
                            const QString& userDir) {
    const bool hadSchemaState = !m_schemas.isEmpty() || !m_currentSchema.isEmpty();
    shutdown(true);
    QScopeGuard notifyCleared([this, hadSchemaState]() {
        if (hadSchemaState) {
            emit schemaChanged();
        }
    });

    const RimePaths paths = RimePaths::discover(dllPath, sharedDir, userDir);
    const QString libPath = paths.library.trimmed();
    const QFileInfo libInfo(libPath);
    if (libPath.isEmpty() || !libInfo.isFile()) {
        m_errorString = libPath.isEmpty()
            ? QStringLiteral("Rime library path could not be discovered.")
            : QStringLiteral("Rime library not found: %1").arg(libPath);
        return false;
    }
    const QString resolvedLib = QDir::cleanPath(libInfo.absoluteFilePath());

    const QString sharedPath = paths.shared.trimmed();
    if (sharedPath.isEmpty()) {
        m_errorString = QStringLiteral("Rime shared data directory could not be discovered.");
        return false;
    }
    const QFileInfo sharedInfo(sharedPath);
    const QString resolvedShared = QDir::cleanPath(sharedInfo.absoluteFilePath());
    const QString defaultYaml = QDir(resolvedShared).filePath(QStringLiteral("default.yaml"));
    if (!sharedInfo.isDir() || !QFileInfo(defaultYaml).isFile()) {
        m_errorString = QStringLiteral("Rime shared data directory or default.yaml not found: %1")
                            .arg(resolvedShared);
        return false;
    }

    const QString userPath = paths.user.trimmed();
    const QString resolvedUser = userPath.isEmpty()
        ? QString()
        : QDir::cleanPath(QDir::fromNativeSeparators(userPath));
    if (resolvedUser.isEmpty() || !QDir::isAbsolutePath(resolvedUser)) {
        m_errorString = QStringLiteral("Rime user data directory is unavailable.");
        return false;
    }
    const QFileInfo userInfo(resolvedUser);
    if (!userInfo.exists()) {
        if (!isUnderAppData(resolvedUser)) {
            m_errorString = QStringLiteral("Rime user data directory does not exist: %1")
                                .arg(resolvedUser);
            return false;
        }
        if (!QDir().mkpath(resolvedUser) || !QFileInfo(resolvedUser).isDir()) {
            m_errorString = QStringLiteral("Failed to create Rime user data directory: %1")
                                .arg(resolvedUser);
            return false;
        }
    } else if (!userInfo.isDir()) {
        m_errorString = QStringLiteral("Rime user data path is not a directory: %1")
                            .arg(resolvedUser);
        return false;
    }

    QScopeGuard cleanup([this]() {
        shutdown(false);
    });

    m_lib.setFileName(resolvedLib);
    if (!m_lib.load()) {
        m_errorString = QStringLiteral("Failed to load Rime library %1: %2")
                            .arg(resolvedLib, m_lib.errorString());
        return false;
    }

    if (!initRimeApi()) {
        return false;
    }

    m_sharedDirBytes = resolvedShared.toUtf8();
    m_userDirBytes = resolvedUser.toUtf8();
    m_appNameBytes = QByteArrayLiteral("rime.weasel-fluent-cpp-qt");

    RimeTraits traits{};
    traits.data_size = static_cast<int>(sizeof(RimeTraits) - sizeof(traits.data_size));
    traits.shared_data_dir = m_sharedDirBytes.constData();
    traits.user_data_dir = m_userDirBytes.constData();
    traits.app_name = m_appNameBytes.constData();
    traits.min_log_level = 2;
    traits.log_dir = "";

    m_fnSetup(&traits);
    m_fnInitialize(&traits);
    m_rimeInitialized = true;

    if (m_fnStartMaintenance) {
        m_fnStartMaintenance(0);
    }
    if (m_fnJoinMaintenanceThread) {
        m_fnJoinMaintenanceThread();
    }

    m_sessionId = m_fnCreateSession();
    if (m_sessionId == 0) {
        m_errorString = QStringLiteral("Failed to create Rime session.");
        return false;
    }

    if (!refreshSchemas(false)) {
        return false;
    }

    m_sharedDirectory = resolvedShared;
    m_userDirectory = resolvedUser;
    m_isLoaded = true;
    m_errorString.clear();
    syncOptions(true);
    cleanup.dismiss();
    notifyCleared.dismiss();
    emit schemaChanged();
    return true;
}

bool RimeEngine::initRimeApi() {
    QStringList missing;
    auto resolveReq = [this, &missing](const char* name) {
        auto sym = m_lib.resolve(name);
        if (!sym) {
            missing.append(QString::fromLatin1(name));
        }
        return sym;
    };

    m_fnSetup = reinterpret_cast<FnRimeSetup>(resolveReq("RimeSetup"));
    m_fnInitialize = reinterpret_cast<FnRimeInitialize>(resolveReq("RimeInitialize"));
    m_fnFinalize = reinterpret_cast<FnRimeFinalize>(resolveReq("RimeFinalize"));
    m_fnCreateSession = reinterpret_cast<FnRimeCreateSession>(resolveReq("RimeCreateSession"));
    m_fnDestroySession = reinterpret_cast<FnRimeDestroySession>(resolveReq("RimeDestroySession"));
    m_fnProcessKey = reinterpret_cast<FnRimeProcessKey>(resolveReq("RimeProcessKey"));
    m_fnGetContext = reinterpret_cast<FnRimeGetContext>(resolveReq("RimeGetContext"));
    m_fnFreeContext = reinterpret_cast<FnRimeFreeContext>(resolveReq("RimeFreeContext"));
    m_fnGetCommit = reinterpret_cast<FnRimeGetCommit>(resolveReq("RimeGetCommit"));
    m_fnFreeCommit = reinterpret_cast<FnRimeFreeCommit>(resolveReq("RimeFreeCommit"));
    m_fnDeployWorkspace = reinterpret_cast<FnRimeDeployWorkspace>(resolveReq("RimeDeployWorkspace"));
    m_fnGetSchemaList = reinterpret_cast<FnRimeGetSchemaList>(resolveReq("RimeGetSchemaList"));
    m_fnFreeSchemaList = reinterpret_cast<FnRimeFreeSchemaList>(resolveReq("RimeFreeSchemaList"));
    m_fnGetCurrentSchema = reinterpret_cast<FnRimeGetCurrentSchema>(resolveReq("RimeGetCurrentSchema"));
    m_fnSelectSchema = reinterpret_cast<FnRimeSelectSchema>(resolveReq("RimeSelectSchema"));

    m_fnStartMaintenance = reinterpret_cast<FnRimeStartMaintenance>(resolveReq("RimeStartMaintenance"));
    m_fnJoinMaintenanceThread = reinterpret_cast<FnRimeJoinMaintenanceThread>(resolveReq("RimeJoinMaintenanceThread"));
    m_fnSelectCandidate = reinterpret_cast<FnRimeSelectCandidate>(m_lib.resolve("RimeSelectCandidate"));
    if (!m_fnSelectCandidate) {
        m_fnSelectCandidate = reinterpret_cast<FnRimeSelectCandidate>(m_lib.resolve("RimeSelectCandidateOnCurrentPage"));
    }
    m_fnCandidateListBegin = reinterpret_cast<FnRimeCandidateListBegin>(m_lib.resolve("RimeCandidateListBegin"));
    m_fnCandidateListNext = reinterpret_cast<FnRimeCandidateListNext>(m_lib.resolve("RimeCandidateListNext"));
    m_fnCandidateListEnd = reinterpret_cast<FnRimeCandidateListEnd>(m_lib.resolve("RimeCandidateListEnd"));
    m_fnClearComposition = reinterpret_cast<FnRimeClearComposition>(m_lib.resolve("RimeClearComposition"));
    m_fnGetOption = reinterpret_cast<FnRimeGetOption>(m_lib.resolve("RimeGetOption"));
    m_fnSetOption = reinterpret_cast<FnRimeSetOption>(m_lib.resolve("RimeSetOption"));

    if (!missing.isEmpty()) {
        m_errorString = QStringLiteral("Missing required Rime symbols: %1")
                            .arg(missing.join(QStringLiteral(", ")));
        return false;
    }
    return true;
}

bool RimeEngine::processKey(int keyCode, int mask) {
    if (m_isLoaded && m_sessionId && m_fnProcessKey) {
        const int res = m_fnProcessKey(m_sessionId, keyCode, mask);
        syncCurrentSchema();
        syncOptions(true);
        updateState();
        return res != 0;
    }
    if (!m_demoMode) {
        return false;
    }

    // Explicit demo simulation logic
    if (m_asciiMode) {
        if (keyCode >= 0x20 && keyCode <= 0x7e) {
            emit committed(QString(QChar(keyCode)));
            return true;
        }
        return false;
    }

    if (keyCode == RIME_KEY_BACKSPACE) {
        if (!m_simInput.isEmpty()) {
            m_simInput.chop(1);
            m_simHighlight = 0;
            updateState();
            return true;
        }
        return false;
    } else if (keyCode == RIME_KEY_ESCAPE) {
        if (!m_simInput.isEmpty()) {
            m_simInput.clear();
            m_simHighlight = 0;
            updateState();
            return true;
        }
        return false;
    } else if (keyCode == RIME_KEY_SPACE) {
        if (!m_simInput.isEmpty()) {
            RimeUiState st = getUiState();
            if (!st.candidates.isEmpty() && m_simHighlight < st.candidates.size()) {
                QString commitStr = st.candidates[m_simHighlight].text;
                m_simInput.clear();
                m_simHighlight = 0;
                emit committed(commitStr);
                updateState();
                return true;
            }
        }
        return false;
    } else if (keyCode == RIME_KEY_UP) {
        if (!m_simInput.isEmpty()) {
            if (m_simHighlight > 0) {
                m_simHighlight--;
                updateState();
                return true;
            }
        }
        return false;
    } else if (keyCode == RIME_KEY_DOWN) {
        if (!m_simInput.isEmpty()) {
            RimeUiState st = getUiState();
            if (m_simHighlight < st.candidates.size() - 1) {
                m_simHighlight++;
                updateState();
                return true;
            }
        }
        return false;
    } else if (keyCode >= '1' && keyCode <= '9') {
        int idx = keyCode - '1';
        return selectCandidate(idx);
    } else if (keyCode >= 0x20 && keyCode <= 0x7e) {
        m_simInput.append(QChar(keyCode));
        m_simHighlight = 0;
        updateState();
        return true;
    }

    return false;
}

bool RimeEngine::processChar(QChar ch) {
    return processKey(ch.unicode(), 0);
}

bool RimeEngine::selectCandidate(int index) {
    if (index < 0) {
        return false;
    }
    if (m_isLoaded && m_sessionId) {
        if (!m_fnSelectCandidate) {
            return false;
        }
        const int res = m_fnSelectCandidate(m_sessionId, static_cast<std::size_t>(index));
        syncCurrentSchema();
        syncOptions(true);
        updateState();
        return res != 0;
    }
    if (!m_demoMode) {
        return false;
    }

    // Explicit demo simulation
    RimeUiState st = getUiState();
    if (index >= 0 && index < st.candidates.size()) {
        QString commitStr = st.candidates[index].text;
        m_simInput.clear();
        m_simHighlight = 0;
        emit committed(commitStr);
        updateState();
        return true;
    }
    return false;
}

RimeUiState RimeEngine::getUiState() {
    RimeUiState state;
    if (m_isLoaded && m_sessionId && m_fnGetContext) {
        RimeContext ctx{};
        ctx.data_size = static_cast<int>(sizeof(RimeContext) - sizeof(ctx.data_size));
        if (m_fnGetContext(m_sessionId, &ctx)) {
            {
                QScopeGuard freeCtx([this, &ctx]() {
                    m_fnFreeContext(&ctx);
                });
                state.isComposing = (ctx.composition.length > 0);
                if (ctx.composition.preedit) {
                    state.preedit = QString::fromUtf8(ctx.composition.preedit);
                }
                state.cursorPos = ctx.composition.cursor_pos;
                state.highlightedIndex = ctx.menu.highlighted_candidate_index;
                state.pageNo = ctx.menu.page_no;
                state.isLastPage = (ctx.menu.is_last_page != 0);

                if (ctx.menu.candidates && ctx.menu.num_candidates > 0) {
                    for (int i = 0; i < ctx.menu.num_candidates; ++i) {
                        CandidateItem item;
                        item.index = i;
                        if (ctx.menu.candidates[i].text) {
                            item.text = QString::fromUtf8(ctx.menu.candidates[i].text);
                        }
                        if (ctx.menu.candidates[i].comment) {
                            item.comment = QString::fromUtf8(ctx.menu.candidates[i].comment);
                        }
                        state.candidates.append(item);
                    }
                }
            }

            // Fetch up to 20 candidates across pages via CandidateList iterator for expanded matrix!
            if (state.isComposing && m_fnCandidateListBegin && m_fnCandidateListNext && m_fnCandidateListEnd) {
                RimeCandidateListIterator iter{};
                if (m_fnCandidateListBegin(m_sessionId, &iter)) {
                    QScopeGuard endIter([this, &iter]() {
                        m_fnCandidateListEnd(&iter);
                    });
                    QVector<CandidateItem> iterCandidates;
                    while (m_fnCandidateListNext(&iter)) {
                        CandidateItem item;
                        item.index = iter.index;
                        if (iter.candidate.text) {
                            item.text = QString::fromUtf8(iter.candidate.text);
                        }
                        if (iter.candidate.comment) {
                            item.comment = QString::fromUtf8(iter.candidate.comment);
                        }
                        iterCandidates.append(item);
                        if (iterCandidates.size() >= 20) {
                            break;
                        }
                    }
                    if (iterCandidates.size() > state.candidates.size()) {
                        state.candidates = iterCandidates;
                    }
                }
            }
        }
        return state;
    }
    if (!m_demoMode) {
        return state;
    }

    // Explicit demo mock candidates for common inputs
    if (!m_simInput.isEmpty()) {
        state.isComposing = true;
        state.preedit = m_simInput;
        state.cursorPos = m_simInput.length();
        state.highlightedIndex = m_simHighlight;
        state.pageNo = 0;
        state.isLastPage = true;

        if (m_simInput == QStringLiteral("nihao")) {
            const QStringList wordsSimp = {
                QStringLiteral("你好"), QStringLiteral("拟好"), QStringLiteral("泥好"), QStringLiteral("你好吗"), QStringLiteral("你好啊"),
                QStringLiteral("逆号"), QStringLiteral("拟豪"), QStringLiteral("妮好"), QStringLiteral("你壕"), QStringLiteral("拟稿"),
                QStringLiteral("泥濠"), QStringLiteral("霓好"), QStringLiteral("腻好"), QStringLiteral("你号"), QStringLiteral("倪豪"),
                QStringLiteral("昵好"), QStringLiteral("猊好"), QStringLiteral("鲵好"), QStringLiteral("溺好"), QStringLiteral("尼好")
            };
            const QStringList wordsTrad = {
                QStringLiteral("你好"), QStringLiteral("擬好"), QStringLiteral("泥好"), QStringLiteral("你好嗎"), QStringLiteral("你好啊"),
                QStringLiteral("逆號"), QStringLiteral("擬豪"), QStringLiteral("妮好"), QStringLiteral("你壕"), QStringLiteral("擬稿"),
                QStringLiteral("泥濠"), QStringLiteral("霓好"), QStringLiteral("膩好"), QStringLiteral("你號"), QStringLiteral("倪豪"),
                QStringLiteral("暱好"), QStringLiteral("猊好"), QStringLiteral("鯢好"), QStringLiteral("溺好"), QStringLiteral("尼好")
            };
            const auto& list = m_simplified ? wordsSimp : wordsTrad;
            for (int i = 0; i < list.size(); ++i) {
                state.candidates.append({i, list[i], QStringLiteral("nh")});
            }
        } else if (m_simInput == QStringLiteral("fluent")) {
            const QStringList fluentWords = {
                QStringLiteral("Fluent-Qt"), QStringLiteral("流畅"), QStringLiteral("流利"), QStringLiteral("fluent"), QStringLiteral("FluentUI"),
                QStringLiteral("流传"), QStringLiteral("流体"), QStringLiteral("流程"), QStringLiteral("流向"), QStringLiteral("流域"),
                QStringLiteral("流量"), QStringLiteral("流浪"), QStringLiteral("流动"), QStringLiteral("流通"), QStringLiteral("流行"),
                QStringLiteral("流水"), QStringLiteral("流失"), QStringLiteral("流言"), QStringLiteral("流览"), QStringLiteral("流星")
            };
            for (int i = 0; i < fluentWords.size(); ++i) {
                state.candidates.append({i, fluentWords[i], QStringLiteral("fl")});
            }
        } else {
            state.candidates.append({0, m_simInput, QStringLiteral("raw")});
            const QString baseWord = m_simplified ? QStringLiteral("候选词") : QStringLiteral("候選詞");
            for (int i = 1; i < 20; ++i) {
                state.candidates.append({i, QStringLiteral("%1 %2").arg(baseWord).arg(i), QString::number(i)});
            }
        }
    }
    return state;
}

QString RimeEngine::getCommitText() {
    if (m_isLoaded && m_sessionId && m_fnGetCommit) {
        RimeCommit commit{};
        commit.data_size = static_cast<int>(sizeof(RimeCommit) - sizeof(commit.data_size));
        if (m_fnGetCommit(m_sessionId, &commit)) {
            QScopeGuard freeCommit([this, &commit]() {
                m_fnFreeCommit(&commit);
            });
            return commit.text ? QString::fromUtf8(commit.text) : QString();
        }
    }
    return QString();
}

void RimeEngine::clear() {
    if (m_isLoaded && m_sessionId) {
        if (m_fnClearComposition) {
            m_fnClearComposition(m_sessionId);
            updateState();
        } else {
            processKey(RIME_KEY_ESCAPE, 0);
        }
        return;
    }
    if (m_demoMode) {
        m_simInput.clear();
        m_simHighlight = 0;
        updateState();
    }
}

bool RimeEngine::deploy() {
    return runMaintenance(m_fnDeployWorkspace);
}

bool RimeEngine::syncUserData() {
    if (!m_isLoaded) return false;
    return runMaintenance(reinterpret_cast<MaintenanceTask>(m_lib.resolve("RimeSyncUserData")));
}

bool RimeEngine::runMaintenance(MaintenanceTask task) {
    if (!m_isLoaded || !task) {
        m_errorString = QStringLiteral("Rime maintenance API is unavailable.");
        return false;
    }
    if (m_sessionId) {
        m_fnDestroySession(m_sessionId);
        m_sessionId = 0;
    }

    const bool deployOk = (task() != 0);
    if (m_fnJoinMaintenanceThread) {
        m_fnJoinMaintenanceThread();
    }
    const QString deployError = deployOk
        ? QString()
        : QStringLiteral("Rime maintenance failed.");

    m_sessionId = m_fnCreateSession();
    if (m_sessionId == 0) {
        const QString err = deployOk
            ? QStringLiteral("Failed to recreate Rime session after maintenance.")
            : deployError;
        shutdown(false);
        m_errorString = err;
        emit schemaChanged();
        return false;
    }

    if (!refreshSchemas(true)) {
        const QString err = deployOk ? m_errorString : deployError;
        shutdown(false);
        m_errorString = err;
        emit schemaChanged();
        return false;
    }

    syncOptions(true);
    updateState();
    m_errorString = deployError;
    return deployOk;
}

QString RimeEngine::readCurrentSchema() const {
    if (!m_sessionId || !m_fnGetCurrentSchema) {
        return {};
    }
    char buf[512]{};
    if (!m_fnGetCurrentSchema(m_sessionId, buf, sizeof(buf))) {
        return {};
    }
    buf[sizeof(buf) - 1] = '\0';
    return QString::fromUtf8(buf).trimmed();
}

bool RimeEngine::refreshSchemas(bool emitIfChanged) {
    if (!m_sessionId || !m_fnGetSchemaList || !m_fnFreeSchemaList || !m_fnGetCurrentSchema) {
        m_errorString = QStringLiteral("Rime schema API is unavailable.");
        return false;
    }

    RimeSchemaList list{};
    if (!m_fnGetSchemaList(&list)) {
        m_errorString = QStringLiteral("RimeGetSchemaList failed.");
        return false;
    }
    QScopeGuard freeList([this, &list]() {
        m_fnFreeSchemaList(&list);
    });

    if (list.size > 0 && !list.list) {
        m_errorString = QStringLiteral("Rime returned an invalid schema list.");
        return false;
    }

    QVector<Schema> nextSchemas;
    nextSchemas.reserve(static_cast<qsizetype>(list.size));
    for (std::size_t i = 0; i < list.size; ++i) {
        const RimeSchemaListItem& item = list.list[i];
        if (!item.schema_id) {
            continue;
        }
        const QString id = QString::fromUtf8(item.schema_id).trimmed();
        if (id.isEmpty()) {
            continue;
        }
        QString name = item.name ? QString::fromUtf8(item.name) : id;
        if (name.isEmpty()) {
            name = id;
        }
        nextSchemas.append({id, name});
    }

    if (nextSchemas.isEmpty()) {
        m_errorString = QStringLiteral("No deployed Rime schemas are available.");
        return false;
    }

    const QString nextCurrent = readCurrentSchema();
    if (nextCurrent.isEmpty() || nextCurrent == QStringLiteral(".default") ||
        !containsSchemaId(nextSchemas, nextCurrent)) {
        m_errorString = nextCurrent.isEmpty()
            ? QStringLiteral("Current Rime schema is unavailable.")
            : QStringLiteral("Current Rime schema is not deployed or valid: %1")
                  .arg(nextCurrent);
        return false;
    }

    const bool changed = (m_currentSchema != nextCurrent) ||
                         !schemaListsEqual(m_schemas, nextSchemas);
    m_schemas = std::move(nextSchemas);
    m_currentSchema = nextCurrent;
    if (emitIfChanged && changed) {
        emit schemaChanged();
    }
    return true;
}

void RimeEngine::syncCurrentSchema() {
    if (!m_isLoaded || !m_sessionId) {
        return;
    }
    const QString actual = readCurrentSchema();
    if (!actual.isEmpty() && actual != QStringLiteral(".default") &&
        containsSchemaId(m_schemas, actual) && actual != m_currentSchema) {
        m_currentSchema = actual;
        emit schemaChanged();
    }
}

void RimeEngine::syncOptions(bool emitIfChanged) {
    if (!m_isLoaded || !m_sessionId || !m_fnGetOption) {
        return;
    }
    const bool ascii = (m_fnGetOption(m_sessionId, "ascii_mode") != 0);
    const bool full = (m_fnGetOption(m_sessionId, "full_shape") != 0);
    const bool simp = (m_fnGetOption(m_sessionId, "simplification") != 0) ||
                      (m_fnGetOption(m_sessionId, "zh_simp") != 0);
    const bool asciiChanged = (ascii != m_asciiMode);
    m_asciiMode = ascii;
    m_fullShape = full;
    m_simplified = simp;
    if (emitIfChanged && asciiChanged) {
        emit modeChanged(m_asciiMode);
    }
}

void RimeEngine::updateState() {
    QString commitText = getCommitText();
    if (!commitText.isEmpty()) {
        emit committed(commitText);
    }
    RimeUiState st = getUiState();
    emit stateChanged(st);
}

void RimeEngine::commitDirectText(const QString& text) {
    if (!text.isEmpty()) {
        clear();
        emit committed(text);
    }
}

void RimeEngine::setAsciiMode(bool ascii) {
    m_asciiMode = ascii;
    if (m_isLoaded && m_sessionId && m_fnSetOption) {
        m_fnSetOption(m_sessionId, "ascii_mode", ascii ? 1 : 0);
    }
    if (ascii) {
        clear();
    }
    updateState();
    emit modeChanged(ascii);
}

void RimeEngine::setFullShape(bool full) {
    m_fullShape = full;
    if (m_isLoaded && m_sessionId && m_fnSetOption) {
        m_fnSetOption(m_sessionId, "full_shape", full ? 1 : 0);
    }
    updateState();
}

void RimeEngine::setSimplified(bool simp) {
    m_simplified = simp;
    if (m_isLoaded && m_sessionId && m_fnSetOption) {
        m_fnSetOption(m_sessionId, "simplification", simp ? 1 : 0);
        m_fnSetOption(m_sessionId, "zh_simp", simp ? 1 : 0);
    }
    updateState();
}

bool RimeEngine::selectSchema(const QString& schemaId) {
    const QString target = schemaId.trimmed();
    if (target.isEmpty()) {
        m_errorString = QStringLiteral("Schema id cannot be empty.");
        return false;
    }

    if (!m_isLoaded) {
        if (!m_demoMode) {
            m_errorString = QStringLiteral("Rime engine is not initialized.");
            return false;
        }
        if (!containsSchemaId(m_schemas, target)) {
            m_errorString = QStringLiteral("Unknown demo schema: %1").arg(target);
            return false;
        }
        const bool changed = (m_currentSchema != target);
        m_currentSchema = target;
        m_errorString.clear();
        updateState();
        if (changed) {
            emit schemaChanged();
        }
        return true;
    }

    if (!m_sessionId || !m_fnSelectSchema || !m_fnGetCurrentSchema) {
        m_errorString = QStringLiteral("Rime schema API is unavailable.");
        return false;
    }
    if (!containsSchemaId(m_schemas, target)) {
        m_errorString = QStringLiteral("Unknown schema: %1").arg(target);
        return false;
    }

    const QByteArray idBytes = target.toUtf8();
    if (m_fnSelectSchema(m_sessionId, idBytes.constData()) == 0) {
        m_errorString = QStringLiteral("Failed to select schema: %1").arg(target);
        return false;
    }

    const QString actual = readCurrentSchema();
    if (actual.isEmpty() || actual == QStringLiteral(".default") ||
        !containsSchemaId(m_schemas, actual)) {
        m_errorString = QStringLiteral("Rime failed to activate schema: %1").arg(target);
        return false;
    }

    const bool changed = (m_currentSchema != actual);
    m_currentSchema = actual;
    syncOptions(true);
    if (actual != target) {
        m_errorString = QStringLiteral("Rime did not switch to schema: %1").arg(target);
        if (changed) {
            emit schemaChanged();
        }
        updateState();
        return false;
    }

    m_errorString.clear();
    if (changed) {
        emit schemaChanged();
    }
    updateState();
    return true;
}
