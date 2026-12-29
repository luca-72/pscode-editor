#ifndef NOTEPAD_H
#define NOTEPAD_H

#include <QMainWindow>
#include <QPlainTextEdit>
#include <QProcess>
#include <QTemporaryDir>
#include <QString>
#include <QByteArray>

class QCompleter;
class QCloseEvent;
class QKeyEvent;
class QPaintEvent;
class QResizeEvent;
class QWidget;

class CodeEditor : public QPlainTextEdit
{
public:
    explicit CodeEditor(QWidget *parent = nullptr);
    int lineNumberAreaWidth() const;
    void paintLineNumberArea(QPaintEvent *event);
    void formatCode();

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    QWidget *lineNumberArea;
    QCompleter *completer;

    QString textUnderCursor() const;
    void insertCompletion(const QString &completion);
    void updateBlockMatching();

protected:
    void keyPressEvent(QKeyEvent *event) override;
};

QT_BEGIN_NAMESPACE
namespace Ui {
class Notepad;
}
QT_END_NAMESPACE

class Notepad : public QMainWindow
{
    Q_OBJECT

public:
    explicit Notepad(QWidget *parent = nullptr);
    ~Notepad() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void runCode();
    void openFile();
    void saveFile();
    void openTutorial();
    void closeTab(int index);
    void stopCode();

private:
    bool saveToFile();
    bool confirmDiscardChanges();
    QPlainTextEdit *currentEditor() const;
    QString &currentEditorFilePath();

    Ui::Notepad *ui;
    QProcess interpreterProcess;
    QTemporaryDir runDirectory;
    QByteArray interpreterErrorOutput;
    QString sourceFilePath;
    QString tutorialFilePath;
    QPlainTextEdit *tutorialEditor = nullptr;

};
#endif // NOTEPAD_H
