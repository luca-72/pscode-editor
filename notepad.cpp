#include "notepad.h"
#include "ui_notepad.h"

#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <QDialog>
#include <QFontDatabase>
#include <QAbstractItemView>
#include <QAction>
#include <QCompleter>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMenu>
#include <QCoreApplication>
#include <QCloseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QRegularExpression>
#include <QShortcut>
#include <QSyntaxHighlighter>
#include <QTabBar>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextEdit>
#include <array>

namespace {

struct ColorTheme {
    const char *name;
    const char *window;
    const char *text;
    const char *surface;
    const char *editor;
    const char *border;
    const char *selection;
    const char *tab;
    const char *muted;
    const char *hover;
    const char *keyword;
    const char *number;
    const char *comment;
    const char *gutter;
    const char *gutterText;
    const char *match;
    const char *matchText;
};

const std::array<ColorTheme, 7> colorThemes{{
    {"kosaraju", "#f2f4f7", "#202a36", "#e4e9ef", "#ffffff", "#c5ced8",
     "#c9def5", "#e8edf2", "#657384", "#d5dee7", "#7048a8", "#9a5a00",
     "#71808c", "#edf1f5", "#697888", "#b8d5f1", "#172b40"},
    {"dijkstra", "#20252b", "#e6edf3", "#303943", "#15191e", "#39434e",
     "#345d86", "#252c33", "#9da7b3", "#3b4652", "#c4a7e7", "#e5b567",
     "#84909b", "#1b2026", "#7f8a96", "#34435a", "#ffffff"},
    {"rmq", "#171b2b", "#e4e8ff", "#252b40", "#101421", "#343b56",
     "#374c78", "#20263a", "#a0a9c8", "#343d59", "#b7a5ff", "#ffc777",
     "#8792b5", "#141827", "#7782a5", "#394d78", "#ffffff"},
    {"aint", "#241f1b", "#e9e1d8", "#332a24", "#1b1714", "#514338",
     "#67503d", "#2c241f", "#b6a89a", "#42362c", "#d6a679", "#e7c991",
     "#8f8275", "#211b17", "#9c8d7e", "#594330", "#f4e9dc"},
    {"aib", "#30252b", "#f2e7e8", "#49363e", "#21191e", "#654b55",
     "#714653", "#3a2c33", "#c0aab2", "#5a414a", "#f0a6b8", "#f5c27a",
     "#b3919e", "#251c21", "#a68b96", "#754a5c", "#ffffff"},
    {"dsu", "#211b35", "#f0e9ff", "#382b52", "#171126",
     "#55416f", "#704ab0", "#2c2241", "#b6a8d0", "#493665", "#e5a5ff",
     "#ffd479", "#a993bf", "#1d162d", "#9b88b8", "#7042a8", "#ffffff"},
    {"kruskal", "#142a30", "#defbff", "#20404a", "#0d2026", "#32606a",
     "#176779", "#19363e", "#91b9c1", "#2b5660", "#75e7d2", "#ffc875",
     "#78a8b1", "#10262c", "#7198a0", "#17677a", "#ffffff"},
}};

void showWarning(QWidget *parent, const QString &title, const QString &text)
{
    QMessageBox messageBox(QMessageBox::Warning, title, text,
                           QMessageBox::Ok, parent);
    messageBox.button(QMessageBox::Ok)->setText("Închide");
    messageBox.exec();
}

class LineNumberArea : public QWidget
{
public:
    explicit LineNumberArea(CodeEditor *editor)
        : QWidget(editor), codeEditor(editor)
    {
    }

    QSize sizeHint() const override
    {
        return QSize(codeEditor->lineNumberAreaWidth(), 0);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        codeEditor->paintLineNumberArea(event);
    }

private:
    CodeEditor *codeEditor;
};

class PseudocodHighlighter : public QSyntaxHighlighter
{
public:
    explicit PseudocodHighlighter(QTextDocument *document,
                                  const ColorTheme &theme)
        : QSyntaxHighlighter(document)
    {
        QTextCharFormat keywordFormat;
        keywordFormat.setForeground(QColor(QString::fromLatin1(theme.keyword)));
        const QRegularExpression keywords(
            QStringLiteral("\\b(citeste|afiseaza|daca|cat_timp|pentru|executa|"
                           "continua|opreste|altfel|atunci|sfarsit_daca|"
                           "sfarsit_pentru|sfarsit_cat_timp|sfarsit_altfel)\\b"));
        rules.append({keywords, keywordFormat});

        QTextCharFormat numberFormat;
        numberFormat.setForeground(QColor(QString::fromLatin1(theme.number)));
        rules.append({QRegularExpression(QStringLiteral("\\b\\d+\\b")),
                      numberFormat});

        QTextCharFormat commentFormat;
        commentFormat.setForeground(QColor(QString::fromLatin1(theme.comment)));
        commentFormat.setFontItalic(true);
        rules.append({QRegularExpression(QStringLiteral("//[^\\n]*")),
                      commentFormat});
    }

protected:
    void highlightBlock(const QString &text) override
    {
        for (const Rule &rule : rules) {
            auto matches = rule.pattern.globalMatch(text);
            while (matches.hasNext()) {
                const auto match = matches.next();
                setFormat(match.capturedStart(), match.capturedLength(),
                          rule.format);
            }
        }
    }

private:
    struct Rule {
        QRegularExpression pattern;
        QTextCharFormat format;
    };
    QList<Rule> rules;
};

} // namespace

CodeEditor::CodeEditor(QWidget *parent)
    : QPlainTextEdit(parent)
    , lineNumberArea(new LineNumberArea(this))
    , completer(new QCompleter(
          QStringList{"afiseaza", "altfel", "atunci", "cat_timp", "citeste",
                      "continua", "daca", "executa", "opreste", "pentru",
                      "sfarsit_altfel", "sfarsit_cat_timp", "sfarsit_daca",
                      "sfarsit_pentru"},
          this))
{
    connect(this, &QPlainTextEdit::blockCountChanged, this, [this]() {
        setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
    });
    connect(this, &QPlainTextEdit::updateRequest, this,
            [this](const QRect &rect, int dy) {
                if (dy)
                    lineNumberArea->scroll(0, dy);
                else
                    lineNumberArea->update(0, rect.y(),
                                           lineNumberArea->width(), rect.height());

                if (rect.contains(viewport()->rect()))
                    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
            });

    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);

    completer->setWidget(this);
    completer->setCompletionMode(QCompleter::PopupCompletion);
    completer->setCaseSensitivity(Qt::CaseSensitive);
    connect(completer, qOverload<const QString &>(&QCompleter::activated),
            this, [this](const QString &completion) {
                insertCompletion(completion);
            });
    connect(this, &QPlainTextEdit::cursorPositionChanged,
            this, &CodeEditor::updateBlockMatching);
    connect(this, &QPlainTextEdit::textChanged,
            this, &CodeEditor::updateBlockMatching);
}

void CodeEditor::setThemeColors(const QColor &newGutterBackground,
                                const QColor &newGutterForeground,
                                const QColor &newMatchBackground,
                                const QColor &newMatchForeground)
{
    gutterBackground = newGutterBackground;
    gutterForeground = newGutterForeground;
    matchBackground = newMatchBackground;
    matchForeground = newMatchForeground;
    update();
    lineNumberArea->update();
    updateBlockMatching();
}

int CodeEditor::lineNumberAreaWidth() const
{
    int digits = 1;
    int lineCount = qMax(1, blockCount());
    while (lineCount >= 10) {
        lineCount /= 10;
        ++digits;
    }
    return 10 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
}

void CodeEditor::paintLineNumberArea(QPaintEvent *event)
{
    QPainter painter(lineNumberArea);
    painter.fillRect(event->rect(), gutterBackground);

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            painter.setPen(gutterForeground);
            painter.drawText(0, top, lineNumberArea->width() - 6,
                             fontMetrics().height(), Qt::AlignRight,
                             QString::number(blockNumber + 1));
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

void CodeEditor::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);
    lineNumberArea->setGeometry(
        QRect(contentsRect().left(), contentsRect().top(),
              lineNumberAreaWidth(), contentsRect().height()));
}

QString CodeEditor::textUnderCursor() const
{
    const QTextCursor cursor = textCursor();
    const QString textBeforeCursor =
        cursor.block().text().left(cursor.positionInBlock());
    const QRegularExpressionMatch match =
        QRegularExpression(QStringLiteral("[A-Za-z0-9_]+$"))
            .match(textBeforeCursor);
    return match.captured();
}

void CodeEditor::insertCompletion(const QString &completion)
{
    QTextCursor cursor = textCursor();
    const QString prefix = textUnderCursor();
    cursor.movePosition(QTextCursor::PreviousCharacter,
                       QTextCursor::KeepAnchor, prefix.size());
    cursor.insertText(completion);
    setTextCursor(cursor);
}

void CodeEditor::keyPressEvent(QKeyEvent *event)
{
    if (completer->popup()->isVisible()) {
        if (event->key() == Qt::Key_Enter ||
            event->key() == Qt::Key_Return ||
            event->key() == Qt::Key_Tab) {
            const QString completion = completer->currentCompletion();
            completer->popup()->hide();
            if (!completion.isEmpty()) {
                insertCompletion(completion);
                return;
            }
        } else if (event->key() == Qt::Key_Escape) {
            completer->popup()->hide();
            return;
        } else if (event->key() == Qt::Key_Up ||
                   event->key() == Qt::Key_Down) {
            event->ignore();
            return;
        }
    }

    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        const QString line = textCursor().block().text();
        const QRegularExpressionMatch indentMatch =
            QRegularExpression(QStringLiteral("^[\\t ]*")).match(line);
        QString indent = indentMatch.captured();
        const QString trimmedLine = line.trimmed();
        if (trimmedLine.endsWith("atunci") ||
            trimmedLine.endsWith("executa") ||
            trimmedLine == "altfel")
            indent += "    ";

        QPlainTextEdit::keyPressEvent(event);
        insertPlainText(indent);
        return;
    }

    QPlainTextEdit::keyPressEvent(event);

    if (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) {
        completer->popup()->hide();
        return;
    }

    const QString prefix = textUnderCursor();
    if (prefix.size() < 2) {
        completer->popup()->hide();
        return;
    }

    completer->setCompletionPrefix(prefix);
    if (completer->completionModel()->rowCount() == 0 ||
        (completer->completionModel()->rowCount() == 1 &&
         completer->currentCompletion() == prefix)) {
        completer->popup()->hide();
        return;
    }

    QRect popupRect = cursorRect();
    popupRect.setWidth(completer->popup()->sizeHintForColumn(0) +
                       completer->popup()->frameWidth() * 2);
    completer->complete(popupRect);
}

void CodeEditor::updateBlockMatching()
{
    struct TokenPosition {
        QString text;
        int position;
    };

    const QRegularExpression tokenPattern(
        QStringLiteral("\\b(daca|sfarsit_daca|pentru|sfarsit_pentru|"
                       "cat_timp|sfarsit_cat_timp|altfel|sfarsit_altfel)\\b"));
    QTextCursor cursor = textCursor();
    const QTextBlock currentBlock = cursor.block();
    const QString line = currentBlock.text();
    int currentPosition = -1;
    QString currentToken;

    auto blockTokens = [&tokenPattern](const QTextBlock &block) {
        QList<TokenPosition> tokens;
        QString text = block.text();
        const int commentPosition = text.indexOf("//");
        if (commentPosition >= 0)
            text.truncate(commentPosition);

        auto matches = tokenPattern.globalMatch(text);
        while (matches.hasNext()) {
            const auto match = matches.next();
            tokens.append({match.captured(),
                           static_cast<int>(block.position() +
                                            match.capturedStart())});
        }
        return tokens;
    };

    const int cursorInLine = cursor.position() - currentBlock.position();
    auto currentMatches = tokenPattern.globalMatch(line);
    while (currentMatches.hasNext()) {
        const auto match = currentMatches.next();
        if (cursorInLine >= match.capturedStart() &&
            cursorInLine <= match.capturedEnd()) {
            currentPosition = currentBlock.position() + match.capturedStart();
            currentToken = match.captured();
            break;
        }
    }

    QString openToken;
    QString closeToken;
    if (currentToken == "daca" || currentToken == "sfarsit_daca") {
        openToken = "daca";
        closeToken = "sfarsit_daca";
    } else if (currentToken == "pentru" ||
               currentToken == "sfarsit_pentru") {
        openToken = "pentru";
        closeToken = "sfarsit_pentru";
    } else if (currentToken == "cat_timp" ||
               currentToken == "sfarsit_cat_timp") {
        openToken = "cat_timp";
        closeToken = "sfarsit_cat_timp";
    } else if (currentToken == "altfel" ||
               currentToken == "sfarsit_altfel") {
        openToken = "altfel";
        closeToken = "sfarsit_altfel";
    }

    QList<QTextEdit::ExtraSelection> selections;
    if (openToken.isEmpty()) {
        setExtraSelections(selections);
        return;
    }

    const bool searchForward = currentToken == openToken;
    int depth = 0;
    int matchingPosition = -1;

    if (searchForward) {
        for (QTextBlock block = currentBlock; block.isValid();
             block = block.next()) {
            const QList<TokenPosition> tokens = blockTokens(block);
            for (const TokenPosition &token : tokens) {
                if (token.position < currentPosition)
                    continue;
                if (token.text == openToken)
                    ++depth;
                else if (token.text == closeToken) {
                    --depth;
                    if (depth == 0) {
                        matchingPosition = token.position;
                        break;
                    }
                }
            }
            if (matchingPosition >= 0)
                break;
        }
    } else {
        for (QTextBlock block = currentBlock; block.isValid();
             block = block.previous()) {
            const QList<TokenPosition> tokens = blockTokens(block);
            for (int i = tokens.size() - 1; i >= 0; --i) {
                const TokenPosition &token = tokens[i];
                if (token.position > currentPosition)
                    continue;
                if (token.text == closeToken)
                    ++depth;
                else if (token.text == openToken) {
                    --depth;
                    if (depth == 0) {
                        matchingPosition = token.position;
                        break;
                    }
                }
            }
            if (matchingPosition >= 0)
                break;
        }
    }

    QTextCharFormat matchFormat;
    matchFormat.setBackground(matchBackground);
    matchFormat.setForeground(matchForeground);
    matchFormat.setFontWeight(QFont::DemiBold);

    auto addSelection = [this, &selections, &matchFormat](int position,
                                                          int length) {
        QTextEdit::ExtraSelection selection;
        selection.cursor = QTextCursor(document());
        selection.cursor.setPosition(position);
        selection.cursor.setPosition(position + length,
                                    QTextCursor::KeepAnchor);
        selection.format = matchFormat;
        selections.append(selection);
    };

    addSelection(currentPosition, currentToken.size());
    if (matchingPosition >= 0) {
        const QString matchingToken =
            searchForward ? closeToken : openToken;
        addSelection(matchingPosition, matchingToken.size());
    }
    setExtraSelections(selections);
}

void CodeEditor::formatCode()
{
    static const QRegularExpression closingBlock(
        QStringLiteral("^sfarsit_(daca|pentru|cat_timp|altfel)\\b"));
    static const QRegularExpression elseBlock(QStringLiteral("^altfel\\b"));
    static const QRegularExpression openingBlock(
        QStringLiteral("^(daca\\b.*\\batunci|pentru\\b.*\\bexecuta|"
                       "cat_timp\\b.*\\bexecuta)\\s*$"));

    QStringList formattedLines;
    int indentation = 0;
    const QStringList lines = toPlainText().split(QLatin1Char('\n'));

    for (const QString &line : lines) {
        const QString content = line.trimmed();
        if (content.isEmpty()) {
            formattedLines.append(QString());
            continue;
        }

        QString statement = content;
        const int commentPosition = statement.indexOf("//");
        if (commentPosition >= 0)
            statement.truncate(commentPosition);
        statement = statement.trimmed();

        const bool closesBlock = closingBlock.match(statement).hasMatch();
        const bool startsElse = elseBlock.match(statement).hasMatch();
        if (closesBlock)
            indentation = qMax(0, indentation - 1);

        formattedLines.append(QString(indentation * 4, QLatin1Char(' ')) +
                              content);

        if (startsElse || openingBlock.match(statement).hasMatch())
            ++indentation;
    }

    QTextCursor cursor = textCursor();
    const int oldBlockNumber = cursor.blockNumber();
    const int oldColumn = cursor.positionInBlock();
    const QString formattedText = formattedLines.join(QLatin1Char('\n'));

    cursor.beginEditBlock();
    cursor.select(QTextCursor::Document);
    cursor.insertText(formattedText);
    cursor.endEditBlock();

    const QTextBlock restoredBlock = document()->findBlockByNumber(oldBlockNumber);
    if (restoredBlock.isValid()) {
        cursor = QTextCursor(restoredBlock);
        cursor.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor,
                            qMin(oldColumn, restoredBlock.length() - 1));
        setTextCursor(cursor);
    }
}

Notepad::Notepad(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::Notepad)
{
    ui->setupUi(this);
    setWindowTitle("Editor de pseudocod");

    QFont editorFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    editorFont.setPointSize(11);
    ui->codeEditor->setFont(editorFont);
    ui->codeEditor->setTabStopDistance(
        4 * ui->codeEditor->fontMetrics().horizontalAdvance(' '));
    ui->programInput->setFont(editorFont);
    ui->output->setFont(editorFont);
    applyTheme(currentTheme);

    connect(ui->tutorialButton, &QPushButton::clicked,
            this, &Notepad::openTutorial);
    connect(ui->themeButton, &QPushButton::clicked,
            this, &Notepad::chooseTheme);
    ui->editorTabs->setTabsClosable(true);
    ui->editorTabs->tabBar()->setTabButton(
        ui->editorTabs->indexOf(ui->sourceTab), QTabBar::RightSide, nullptr);
    connect(ui->editorTabs, &QTabWidget::tabCloseRequested,
            this, &Notepad::closeTab);
    connect(ui->openButton, &QPushButton::clicked,
            this, &Notepad::openFile);
    connect(ui->saveButton, &QPushButton::clicked,
            this, &Notepad::saveFile);
    connect(ui->formatButton, &QPushButton::clicked,
            ui->codeEditor, &CodeEditor::formatCode);
    connect(ui->runButton, &QPushButton::clicked,
            this, &Notepad::runCode);
    connect(ui->stopButton, &QPushButton::clicked,
            this, &Notepad::stopCode);
    ui->stopButton->setEnabled(false);
    auto *openShortcut = new QShortcut(QKeySequence::Open, this);
    connect(openShortcut, &QShortcut::activated, this, &Notepad::openFile);
    auto *saveShortcut = new QShortcut(QKeySequence::Save, this);
    connect(saveShortcut, &QShortcut::activated, this, &Notepad::saveFile);
    auto *runShortcut = new QShortcut(QKeySequence(Qt::Key_F5), this);
    connect(runShortcut, &QShortcut::activated, this, &Notepad::runCode);

    connect(ui->editorTabs, &QTabWidget::currentChanged, this, [this](int index) {
        const bool sourceSelected =
            ui->editorTabs->widget(index) == ui->sourceTab;
        ui->runButton->setEnabled(sourceSelected &&
                                  interpreterProcess.state() == QProcess::NotRunning);
    });

    connect(&interpreterProcess, &QProcess::readyReadStandardOutput, this, [this]() {
        ui->output->insertPlainText(QString::fromUtf8(interpreterProcess.readAllStandardOutput()));
    });
    connect(&interpreterProcess, &QProcess::readyReadStandardError, this, [this]() {
        const QByteArray errorText = interpreterProcess.readAllStandardError();
        interpreterErrorOutput.append(errorText);
        ui->output->insertPlainText(QString::fromUtf8(errorText));
    });
    connect(&interpreterProcess, &QProcess::finished, this,
            [this](int, QProcess::ExitStatus) {
                ui->stopButton->setEnabled(false);
                ui->runButton->setEnabled(
                    ui->editorTabs->currentWidget() == ui->sourceTab);
                const QByteArray remainingError =
                    interpreterProcess.readAllStandardError();
                if (!remainingError.isEmpty()) {
                    interpreterErrorOutput.append(remainingError);
                    ui->output->insertPlainText(
                        QString::fromUtf8(remainingError));
                }
                if (!interpreterErrorOutput.trimmed().isEmpty()) {
                    showWarning(
                        this, "Eroare în program",
                        QString::fromUtf8(interpreterErrorOutput).trimmed());
                }
            });
    connect(&interpreterProcess, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error) {
                if (error == QProcess::FailedToStart) {
                    ui->output->appendPlainText(
                        "Nu s-a putut porni interpretorul.");
                    ui->stopButton->setEnabled(false);
                    ui->runButton->setEnabled(
                        ui->editorTabs->currentWidget() == ui->sourceTab);
                }
            });
}

Notepad::~Notepad()
{
    delete ui;
}

void Notepad::chooseTheme()
{
    QMenu menu(this);
    for (int i = 0; i < static_cast<int>(colorThemes.size()); ++i) {
        QAction *action =
            menu.addAction(QString::fromUtf8(colorThemes[i].name));
        action->setCheckable(true);
        action->setChecked(i == currentTheme);
        action->setData(i);
    }

    QAction *chosen = menu.exec(
        ui->themeButton->mapToGlobal(QPoint(0, ui->themeButton->height())));
    if (chosen != nullptr)
        applyTheme(chosen->data().toInt());
}

void Notepad::applyTheme(int index)
{
    if (index < 0 || index >= static_cast<int>(colorThemes.size()))
        return;

    currentTheme = index;
    const ColorTheme &theme = colorThemes[index];
    auto color = [](const char *value) {
        return QString::fromLatin1(value);
    };

    const QString style = QStringLiteral(
        "QMainWindow, QWidget { background-color: %1; color: %2; }"
        "QPushButton { background-color: %3; color: %2; border: 1px solid %5;"
        " border-radius: 4px; padding: 6px 12px; }"
        "QPushButton:hover { background-color: %9; }"
        "QPushButton:disabled { color: %8; }"
        "QPlainTextEdit { background-color: %4; color: %2; border: 1px solid %5;"
        " border-radius: 4px; padding: 8px; selection-background-color: %6; }"
        "CodeEditor { border-left: none; }"
        "QTabWidget::pane { border: 1px solid %5; border-radius: 4px; }"
        "QTabBar::tab { background: %7; color: %8; padding: 7px 14px;"
        " border: 1px solid %5; }"
        "QTabBar::tab:selected { background: %4; color: %2;"
        " border-bottom-color: %4; }"
        "QLabel { color: %8; font-weight: bold; }"
        "QStatusBar { background-color: %1; }"
        "QMenu { background-color: %3; color: %2; border: 1px solid %5; }"
        "QMenu::item:selected { background-color: %6; }"
        "QToolTip { background-color: %3; color: %2; border: 1px solid %5; }")
        .arg(color(theme.window))
        .arg(color(theme.text))
        .arg(color(theme.surface))
        .arg(color(theme.editor))
        .arg(color(theme.border))
        .arg(color(theme.selection))
        .arg(color(theme.tab))
        .arg(color(theme.muted))
        .arg(color(theme.hover));
    setStyleSheet(style);

    ui->themeButton->setText(
        QStringLiteral("Temă: %1").arg(QString::fromUtf8(theme.name)));
    ui->codeEditor->setThemeColors(
        QColor(QString::fromLatin1(theme.gutter)),
        QColor(QString::fromLatin1(theme.gutterText)),
        QColor(QString::fromLatin1(theme.match)),
        QColor(QString::fromLatin1(theme.matchText)));

    delete codeHighlighter;
    codeHighlighter =
        new PseudocodHighlighter(ui->codeEditor->document(), theme);
}

void Notepad::openTutorial()
{
    if (tutorialEditor == nullptr) {
        const QString path =
            QStringLiteral("/home/pnt/projects/pseudocod_oficial/tutorial.txt");
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            showWarning(this, "Deschidere eșuată",
                        "Nu s-a putut deschide fișierul ghidului.");
            return;
        }

        tutorialEditor = new QPlainTextEdit;
        QFont editorFont = ui->codeEditor->font();
        tutorialEditor->setFont(editorFont);
        tutorialEditor->setTabStopDistance(
            4 * tutorialEditor->fontMetrics().horizontalAdvance(' '));
        tutorialEditor->setPlainText(QString::fromUtf8(file.readAll()));
        tutorialEditor->document()->setModified(false);
        tutorialFilePath = path;
        const int tabIndex = ui->editorTabs->addTab(tutorialEditor, "Ghid");
        ui->editorTabs->setCurrentIndex(tabIndex);
    } else {
        ui->editorTabs->setCurrentWidget(tutorialEditor);
    }
}

void Notepad::closeTab(int index)
{
    if (ui->editorTabs->widget(index) == tutorialEditor) {
        ui->editorTabs->setCurrentIndex(index);
        if (!confirmDiscardChanges())
            return;

        ui->editorTabs->removeTab(index);
        tutorialEditor->deleteLater();
        tutorialEditor = nullptr;
        tutorialFilePath.clear();
    }
}

void Notepad::closeEvent(QCloseEvent *event)
{
    const int previousTab = ui->editorTabs->currentIndex();
    const QList<QWidget *> tabs = tutorialEditor
        ? QList<QWidget *>{ui->sourceTab, tutorialEditor}
        : QList<QWidget *>{ui->sourceTab};

    for (QWidget *tab : tabs) {
        ui->editorTabs->setCurrentWidget(tab);
        if (!confirmDiscardChanges()) {
            ui->editorTabs->setCurrentIndex(previousTab);
            event->ignore();
            return;
        }
    }

    event->accept();
}

void Notepad::openFile()
{
    if (!confirmDiscardChanges())
        return;

    QFileDialog dialog(this, "Deschide fișier pseudocod",
                       currentEditorFilePath());
    dialog.setOption(QFileDialog::DontUseNativeDialog);
    dialog.setNameFilter("Fișiere pseudocod (*.pseudo *.txt);;Toate fișierele (*)");
    dialog.setFileMode(QFileDialog::ExistingFile);
    dialog.setAcceptMode(QFileDialog::AcceptOpen);
    dialog.setLabelText(QFileDialog::LookIn, "Locație:");
    dialog.setLabelText(QFileDialog::FileName, "Nume fișier:");
    dialog.setLabelText(QFileDialog::FileType, "Tipul fișierului:");
    dialog.setLabelText(QFileDialog::Accept, "Deschide");
    dialog.setLabelText(QFileDialog::Reject, "Anulează");
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString path = dialog.selectedFiles().value(0);
    if (path.isEmpty())
        return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        showWarning(this, "Deschidere eșuată",
                    "Nu s-a putut deschide fișierul ales.");
        return;
    }

    QPlainTextEdit *editor = currentEditor();
    editor->setPlainText(QString::fromUtf8(file.readAll()));
    currentEditorFilePath() = path;
    editor->document()->setModified(false);
    setWindowTitle(QFileInfo(path).fileName() + " - Editor de pseudocod");
}

void Notepad::saveFile()
{
    saveToFile();
}

bool Notepad::saveToFile()
{
    QString &filePath = currentEditorFilePath();
    QString path = filePath;
    if (path.isEmpty()) {
        QFileDialog dialog(this, "Salvează fișier pseudocod");
        dialog.setOption(QFileDialog::DontUseNativeDialog);
        dialog.setNameFilter(
            "Fișiere pseudocod (*.pseudo *.txt);;Toate fișierele (*)");
        dialog.setFileMode(QFileDialog::AnyFile);
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setLabelText(QFileDialog::LookIn, "Locație:");
        dialog.setLabelText(QFileDialog::FileName, "Nume fișier:");
        dialog.setLabelText(QFileDialog::FileType, "Tipul fișierului:");
        dialog.setLabelText(QFileDialog::Accept, "Salvează");
        dialog.setLabelText(QFileDialog::Reject, "Anulează");
        if (dialog.exec() == QDialog::Accepted)
            path = dialog.selectedFiles().value(0);
        if (path.isEmpty())
            return false;
    }

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        showWarning(this, "Salvare eșuată",
                    "Nu s-a putut salva fișierul ales.");
        return false;
    }

    QPlainTextEdit *editor = currentEditor();
    const QByteArray source = editor->toPlainText().toUtf8();
    if (file.write(source) != source.size()) {
        showWarning(this, "Salvare eșuată",
                    "Nu s-a putut scrie în fișierul ales.");
        return false;
    }

    filePath = path;
    editor->document()->setModified(false);
    setWindowTitle(QFileInfo(path).fileName() + " - Editor de pseudocod");
    return true;
}

bool Notepad::confirmDiscardChanges()
{
    if (!currentEditor()->document()->isModified())
        return true;

    QMessageBox messageBox(
        QMessageBox::Question, "Modificări nesalvate",
        "Salvezi modificările înainte de a continua?",
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    messageBox.button(QMessageBox::Save)->setText("Salvează");
    messageBox.button(QMessageBox::Discard)->setText("Renunță la modificări");
    messageBox.button(QMessageBox::Cancel)->setText("Anulează");
    messageBox.exec();
    const QMessageBox::StandardButton answer =
        messageBox.standardButton(messageBox.clickedButton());

    if (answer == QMessageBox::Save)
        return saveToFile();
    return answer == QMessageBox::Discard;
}

QPlainTextEdit *Notepad::currentEditor() const
{
    if (tutorialEditor != nullptr &&
        ui->editorTabs->currentWidget() == tutorialEditor)
        return tutorialEditor;
    return ui->codeEditor;
}

QString &Notepad::currentEditorFilePath()
{
    if (tutorialEditor != nullptr &&
        ui->editorTabs->currentWidget() == tutorialEditor)
        return tutorialFilePath;
    return sourceFilePath;
}

void Notepad::runCode()
{
    if (ui->editorTabs->currentWidget() != ui->sourceTab)
        return;
    if (interpreterProcess.state() != QProcess::NotRunning)
        return;

    const QString programInput = ui->programInput->toPlainText();

    const QString sourcePath = QDir(runDirectory.path()).filePath("pseudocod.txt");
    QFile sourceFile(sourcePath);
    if (!sourceFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        showWarning(
            this, "Eroare", "Nu s-a putut pregăti fișierul pseudocodului.");
        return;
    }

    const QByteArray source = ui->codeEditor->toPlainText().toUtf8();
    if (sourceFile.write(source) != source.size()) {
        showWarning(
            this, "Eroare", "Nu s-a putut scrie fișierul pseudocodului.");
        return;
    }
    sourceFile.close();

    QString interpreterPath = QDir(QCoreApplication::applicationDirPath())
                                  .filePath("pseudocode_interpreter");
#ifdef Q_OS_WIN
    interpreterPath += ".exe";
#endif

    ui->output->clear();
    interpreterErrorOutput.clear();
    ui->runButton->setEnabled(false);
    interpreterProcess.setWorkingDirectory(runDirectory.path());
    interpreterProcess.setProgram(interpreterPath);
    interpreterProcess.start();

    if (!interpreterProcess.waitForStarted(5000)) {
        ui->output->appendPlainText("Nu s-a putut porni interpretorul.");
        ui->stopButton->setEnabled(false);
        ui->runButton->setEnabled(true);
        return;
    }

    ui->stopButton->setEnabled(
        interpreterProcess.state() != QProcess::NotRunning);

    QByteArray inputBytes = programInput.toUtf8();
    if (!inputBytes.isEmpty() && !inputBytes.endsWith('\n'))
        inputBytes.append('\n');
    interpreterProcess.write(inputBytes);
    interpreterProcess.closeWriteChannel();
}

void Notepad::stopCode()
{
    if (interpreterProcess.state() == QProcess::NotRunning)
        return;

    ui->stopButton->setEnabled(false);
    ui->output->appendPlainText("Execuția a fost oprită.");
    interpreterProcess.kill();
}
