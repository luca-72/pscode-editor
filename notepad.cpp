#include "notepad.h"
#include "ui_notepad.h"

#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <QFontDatabase>
#include <QAbstractItemView>
#include <QCompleter>
#include <QKeyEvent>
#include <QMessageBox>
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

namespace {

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
    explicit PseudocodHighlighter(QTextDocument *document)
        : QSyntaxHighlighter(document)
    {
        QTextCharFormat keywordFormat;
        keywordFormat.setForeground(QColor("#c4a7e7"));
        const QRegularExpression keywords(
            QStringLiteral("\\b(citeste|afiseaza|daca|cat_timp|pentru|executa|"
                           "continua|opreste|altfel|atunci|sfarsit_daca|"
                           "sfarsit_pentru|sfarsit_cat_timp|sfarsit_altfel)\\b"));
        rules.append({keywords, keywordFormat});

        QTextCharFormat numberFormat;
        numberFormat.setForeground(QColor("#e5b567"));
        rules.append({QRegularExpression(QStringLiteral("\\b\\d+\\b")),
                      numberFormat});

        QTextCharFormat commentFormat;
        commentFormat.setForeground(QColor("#84909b"));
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
    painter.fillRect(event->rect(), QColor("#1b2026"));

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            painter.setPen(QColor("#7f8a96"));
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
    matchFormat.setBackground(QColor("#34435a"));
    matchFormat.setForeground(QColor("#ffffff"));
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
    setWindowTitle("Pseudocod Editor");

    QFont editorFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    editorFont.setPointSize(11);
    ui->codeEditor->setFont(editorFont);
    ui->codeEditor->setTabStopDistance(
        4 * ui->codeEditor->fontMetrics().horizontalAdvance(' '));
    ui->programInput->setFont(editorFont);
    ui->output->setFont(editorFont);
    new PseudocodHighlighter(ui->codeEditor->document());

    setStyleSheet(
        "QMainWindow, QWidget { background-color: #20252b; color: #e6edf3; }"
        "QPushButton { background-color: #303943; border: 1px solid #46515d;"
        " border-radius: 4px; padding: 6px 14px; }"
        "QPushButton:hover { background-color: #3b4652; }"
        "QPushButton:disabled { color: #7d8590; }"
        "QPlainTextEdit { background-color: #15191e; color: #e6edf3;"
        " border: 1px solid #39434e; border-radius: 4px; padding: 8px;"
        " selection-background-color: #345d86; }"
        "CodeEditor { border-left: none; }"
        "QTabWidget::pane { border: 1px solid #39434e; border-radius: 4px; }"
        "QTabBar::tab { background: #252c33; color: #aeb8c2;"
        " padding: 7px 14px; border: 1px solid #39434e; }"
        "QTabBar::tab:selected { background: #15191e; color: #e6edf3;"
        " border-bottom-color: #15191e; }"
        "QLabel { color: #9da7b3; font-weight: bold; }"
        "QStatusBar { background-color: #20252b; }");

    connect(ui->tutorialButton, &QPushButton::clicked,
            this, &Notepad::openTutorial);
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
                    QMessageBox::warning(
                        this, "Program error",
                        QString::fromUtf8(interpreterErrorOutput).trimmed());
                }
            });
    connect(&interpreterProcess, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error) {
                if (error == QProcess::FailedToStart) {
                    ui->output->appendPlainText("Could not start the interpreter.");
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

void Notepad::openTutorial()
{
    if (tutorialEditor == nullptr) {
        tutorialEditor = new QPlainTextEdit;
        QFont editorFont = ui->codeEditor->font();
        tutorialEditor->setFont(editorFont);
        tutorialEditor->setTabStopDistance(
            4 * tutorialEditor->fontMetrics().horizontalAdvance(' '));
        tutorialEditor->setPlaceholderText("Write tutorial notes here...");
        const int tabIndex = ui->editorTabs->addTab(tutorialEditor, "Tutorial");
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

    const QString path = QFileDialog::getOpenFileName(
        this, "Open pseudocod file", currentEditorFilePath(),
        "Pseudocod files (*.pseudo *.txt);;All files (*)");
    if (path.isEmpty())
        return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "Open file",
                             "Could not open the selected file.");
        return;
    }

    QPlainTextEdit *editor = currentEditor();
    editor->setPlainText(QString::fromUtf8(file.readAll()));
    currentEditorFilePath() = path;
    editor->document()->setModified(false);
    setWindowTitle(QFileInfo(path).fileName() + " - Pseudocod Editor");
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
        path = QFileDialog::getSaveFileName(
            this, "Save pseudocod file", {},
            "Pseudocod files (*.pseudo *.txt);;All files (*)");
        if (path.isEmpty())
            return false;
    }

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "Save file",
                             "Could not save the selected file.");
        return false;
    }

    QPlainTextEdit *editor = currentEditor();
    const QByteArray source = editor->toPlainText().toUtf8();
    if (file.write(source) != source.size()) {
        QMessageBox::warning(this, "Save file",
                             "Could not write the selected file.");
        return false;
    }

    filePath = path;
    editor->document()->setModified(false);
    setWindowTitle(QFileInfo(path).fileName() + " - Pseudocod Editor");
    return true;
}

bool Notepad::confirmDiscardChanges()
{
    if (!currentEditor()->document()->isModified())
        return true;

    const QMessageBox::StandardButton answer = QMessageBox::question(
        this, "Unsaved changes",
        "Save changes before continuing?",
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);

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
        QMessageBox::warning(this, "Error", "Could not prepare the pseudocode file.");
        return;
    }

    const QByteArray source = ui->codeEditor->toPlainText().toUtf8();
    if (sourceFile.write(source) != source.size()) {
        QMessageBox::warning(this, "Error", "Could not write the pseudocode file.");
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
        ui->output->appendPlainText("Could not start the interpreter.");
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
    ui->output->appendPlainText("Execution stopped.");
    interpreterProcess.kill();
}
