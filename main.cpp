/*
 * Визуализация сортировок — Qt 5.15
 * Односвязный список
 *
 * Наглядный сценарий:
 *   1. Индексы двигаются (зелёный = i, жёлтый = j)
 *   2. После перемещения — мигание (красные)
 *   3. Затем сравнение / обмен
 *   4. Индекс продолжает движение
 */

#include <QApplication>
#include <QWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QComboBox>
#include <QSpinBox>
#include <QSlider>
#include <QPainter>
#include <QPaintEvent>
#include <QRandomGenerator>
#include <algorithm>
#include <vector>

// Глоб типы и объекты и старт программы=====================================
// Узел односвязного списка
struct Node {
    int   value;// элемент
    Node* next;// указатель на след узел
};

// Фазы визуализации одного шага
enum VisPhase {
    PhaseMove,      //0 индекс(ы) только что переместились
    PhaseBlink,     //1 мигаем сравниваемые элементы
    PhaseAction     //2 выполняем сравнение / обмен
};

// ============================================================
// Глобальная переменная вызвана ниже - все проинциализируется "нулями"
struct State {
    //список и масштаб отрисовки
    Node* head;//голова списка
    int   size;//текущее число узлов в списке (границы и ширина столбцов)
    int   maxValue;//макс знач среди узлов списка (для отрисовки)

    int   algo;// 0 Bubble, 1 Insertion

    int   genMin;//границы генерируемых чисел
    int   genMax;
    int   arrayType;//тип распределения данных

    // Индексы алгоритма
    int   pass; //номер текущего внешнего прохода
    Node* iNode; // внешний индекс  → ЗЕЛЁНЫЙ
    Node* jNode; // внутренний индекс → ЖЁЛТЫЙ
    Node* minNode; // для Selection
    int   key;// может быть использован для хранения элементов
    bool  innerStarted;// флаг инициализации внутреннего прохода, если false - Jnode укажет на начало списка (для след запуска)

    // Подсветка сравнения
    Node* comparing1;//(узел) один элемент пары сравнения
    Node* comparing2;//другой

    // Управление фазами
    VisPhase phase;//будет обрабатывать акт действия на текущем тике ontimer()
    int      blinkLeft;         // (просто визуал) сколько тиков мигания осталось

    //Состояние выполнения и другие данные
    int   comparisons;// счётчик выполненных сравнений элементов с начала текущего запуска
    int   swaps;// счётчик обменов/перестановок с начала текущего запуска

    bool  running;//(true, пока идет сортировка (таймер); false на паузе или после остановки)
    bool  finished;//флаг завершения сортировки
    int   speedMs;// QTimer в миллисекундах (задаёт скорость шагов анимации)
};

State g;//глоб структура

// ============================================================
//                     Для списка
// ============================================================

Node* createNode(int value)
{
    Node* n = new Node;
    n->value = value;
    n->next  = nullptr;
    return n;
}

// Ответ: передаём Node** (адрес указателя head), чтобы функция могла освободить все узлы
// и занулить сам head в вызывающем коде (при передаче по значению обнулилась бы только копия).
void clearList(Node** head)//+
{
    //Освобождение памяти односвязного списка и сброс головы в nullptr
    if (!head || !*head) return;//передан ли адрес и был ли в переданном адресе список

    Node* cur = *head;
    while (cur) {//пока не упремся в хвост
        Node* next = cur->next;
        delete cur;//удаляем (освобождаем)
        cur = next;
    }
    *head = nullptr;
}

// Создание списка из массива
void buildListFromArray(Node** head, int *mas, int size)//+
{
    //Сначала чистим старый список, затем строим новый в хвост
    clearList(head);
    if (!head || !mas || size <= 0) return;

    Node* tail = nullptr;
    for (int i = 0; i < size; ++i) {
        Node* n = createNode(mas[i]);//создаем узел с значением элемента по индексу из массива
        if (!*head) {//если переданный список пуст (1я итерация)
            *head = n;
            tail  = n;
        }
        else {
            tail->next = n;//двигаем хвост на след элемент
            tail = n;
        }
    }
}

int findMax(Node* head)
{
    if (!head) return 1;//не меняем будущие пропорции столбцов если список пуст
    int m = head->value;//инициализируем максимум
    for (Node* p = head->next; p; p = p->next)//пока p не дойдет до nullptr идем к след эл-ту
        if (p->value > m) m = p->value;//текущий больше последнего найденного максимального значения
    return m;
}

// ============================================================
//                     Генерация данных
// ============================================================

// Генерация массива по типу из comboType
int* createArray(int size, int minVal, int maxVal, int type)//из generatenewdata
{
    if (size <= 0) return nullptr; // если размер некорректен (меньше или равен 0) — возвращаем пустой указатель
    if (minVal > maxVal) std::swap(minVal, maxVal); // если пользователь перепутал границы («от» больше «до»), меняем их местами

    int* arr = new int[size]; // выделяем в куче временный массив из size целых чисел
    auto* rng = QRandomGenerator::global(); // берём глобальный генератор случайных чисел Qt достает с помощью ::global готовый генератор (указатель) auto* вместо QRandomGenerator*

    for (int i = 0; i < size; ++i) // заполняем массив случайными числами от minVal до maxVal включительно
        arr[i] = static_cast<int>(rng->bounded(minVal, maxVal + 1)); // bounded не включает правую границу, поэтому передаём maxVal + 1 (QRandomGenerator) и каст типа переменной int

    if (type == 1) {
        // Обратный порядок
        std::sort(arr, arr + size, std::greater<int>()); // сортируем массив по убыванию (от большего к меньшему) greater - предыд больше текущ, сначала указаны начало и конец
    }
    else if (type == 2) {
        // Почти отсортированный (несколько локальных перестановок)
        std::sort(arr, arr + size); // сначала сортируем массив по возрастанию
        int swapsCount = std::max(1, size / 8); // вычисляем число случайных обменов (примерно 1/8 длины, но не меньше 1)
        for (int s = 0; s < swapsCount; ++s) { // выполняем swapsCount случайных перестановок
            int a = static_cast<int>(rng->bounded(size)); // выбираем случайный первый индекс [0; size)
            int b = static_cast<int>(rng->bounded(size)); // выбираем случайный второй индекс [0; size)
            std::swap(arr[a], arr[b]); // меняем элементы по индексам a и b местами
        }
    }
    else if (type == 3) {
        // Мало уникальных значений
        int span = std::max(1, maxVal - minVal + 1); // вычисляем ширину диапазона значений (минимум 1)
        int buckets = std::min(4, span); // ограничиваем число уникальных «корзин» до 4 (или меньше, если диапазон узкий)
        for (int i = 0; i < size; ++i) { // переписываем элементы так, чтобы повторялись значения из корзин
            int idx = static_cast<int>(rng->bounded(buckets)); // выбираем номер корзины [0; buckets)
            arr[i] = minVal + (idx * (span - 1)) / std::max(1, buckets - 1); // переводим номер корзины в значение внутри [minVal; maxVal]
        }
    }

    return arr; // возвращаем указатель на сгенерированный массив, если type не запустится будет случайный тип упорядочения (0)
}

void generateNewData()//--> buildlistfromarray
{
    //Генерация списка и обновление полей состояния g
    const int SIZE = 16; // задаём фиксированное число элементов (столбиков) в списке
    int* arr = createArray(SIZE, g.genMin, g.genMax, g.arrayType); // генерируем массив по текущим настройкам диапазона и типа
    buildListFromArray(&(g.head), arr, SIZE); // очищаем старый список и собираем новый односвязный список из элементов arr, начало хранит глоб g.head
    delete[] arr; // освобождаем временный массив, так как его значения уже скопированы в узлы списка

    g.size     = SIZE; // сохраняем количество узлов в глобальном состоянии
    g.maxValue = findMax(g.head); // находим максимальное значение списка для нормировки высоты столбиков
    if (g.maxValue < 1) g.maxValue = 1; // страховка от деления на ноль при отрисовке пустого/нулевого списка
}

// ============================================================
void resetAlgorithmState()//инициализируем глоб пер-е после перезапуска
{
    g.pass         = 0;
    g.iNode        = g.head;//начало списка для сортировки
    g.jNode        = nullptr;
    g.minNode      = nullptr;
    g.key          = 0;
    g.innerStarted = false;

    g.comparing1   = nullptr;
    g.comparing2   = nullptr;

    g.phase        = PhaseMove;//VisPhase 0 (enum)
    g.blinkLeft    = 0;

    g.comparisons  = 0;
    g.swaps        = 0;

    g.running      = false;
    g.finished     = false;
}

// ============================================================
//          ПОШАГОВЫЕ АЛГОРИТМЫ С ФАЗАМИ ВИЗУАЛИЗАЦИИ
// ============================================================

void startBlink(Node* a, Node* b)
{
    g.comparing1 = a;
    g.comparing2 = b;
    g.blinkLeft  = 5;//5 миганий перед PhaseAction
    g.phase      = PhaseBlink;
}

// Вспомогательная функция: найти узел, предшествующий target
static Node* prevNode(Node* head, Node* target)
{
    if (!head || head == target) return nullptr;//началу нет предшественника
    for (Node* p = head; p && p->next; p = p->next) {
        if (p->next == target) return p;
    }
    return nullptr;
}

// -------------------- Bubble --------------------??
bool stepBubble()
{
    if (!g.head || g.size < 2) return true;//список < 2 жл-ов уже отсортрован

    // --- PhaseMove: двигаем j ---
    if (g.phase == PhaseMove) {
        if (!g.innerStarted) {//?
            g.jNode = g.head;
            g.innerStarted = true;
            // показали начальное положение j
            return false;//сортировка (или ее последний шаг) не сделаны
        }

        if (g.jNode && g.jNode->next) {//если существуют?
            // Готовимся сравнивать текущую пару -> запускаем мигание
            startBlink(g.jNode, g.jNode->next);
            return false;
        }

        // Конец прохода
        g.pass++;//число проходов?
        g.innerStarted = false;
        g.jNode = nullptr;
        g.comparing1 = g.comparing2 = nullptr;

        if (g.pass >= g.size - 1)//?
            return true;

        g.phase = PhaseMove;
        return false;
    }

    // --- PhaseBlink обрабатывается в onTimer (просто мигаем) ---

    // --- PhaseAction: реальное сравнение ---
    if (g.phase == PhaseAction) {
        g.comparing1 = g.jNode;
        g.comparing2 = g.jNode->next;
        g.comparisons++;//увел счетчик сравнений

        if (g.jNode->value > g.jNode->next->value) {
            std::swap(g.jNode->value, g.jNode->next->value);
            g.swaps++;//увел счетчик обменов
        }

        // Сдвигаем j дальше
        g.jNode = g.jNode->next;//?
        g.comparing1 = g.comparing2 = nullptr;
        g.phase = PhaseMove;       // следующий тик покажет новое положение j
        return false;
    }

    return false;
}

// -------------------- Insertion (сортировка вставками) --------------------???
bool stepInsertion()
{
    //Пошаговая сортировка вставками по односвязному списку
    if (!g.head || g.size < 2) return true; // пустой список или 1 элемент уже отсортированы — завершаем

    if (g.phase == PhaseMove) { // фаза 1: выставляем курсоры или выбираем пару для мигания
        if (!g.innerStarted) { // если проход для текущего элемента ещё не запускался
            if (!g.iNode) g.iNode = g.head->next; // первый узел (head) считаем отсортированным префиксом, начинаем со второго
            if (!g.iNode) return true; // если второго узла нет — сортировка окончена

            g.jNode = g.iNode; // ставим жёлтый курсор jNode на текущий вставляемый элемент
            g.innerStarted = true; // отмечаем, что внутренний проход инициализирован
            return false; // выходим, чтобы onTimer перерисовал кадр с позициями iNode и jNode
        }

        Node* prev = prevNode(g.head, g.jNode); // ищем левого соседа jNode (в односвязном списке нет указателя назад)
        if (prev) { // если сосед слева существует
            startBlink(prev, g.jNode); // запускаем красное мигание пары (prev, jNode) и переходим в PhaseBlink
            return false; // ждём завершения тиков мигания перед сравнением
        }

        // Дошли до начала списка — переходим к следующему iNode
        g.iNode = g.iNode->next; // сдвигаем зелёный курсор iNode на следующий узел
        g.jNode = nullptr; // сбрасываем жёлтый курсор
        g.innerStarted = false; // сбрасываем флаг для инициализации следующего прохода
        g.comparing1 = g.comparing2 = nullptr; // снимаем подсветку сравниваемых узлов

        if (!g.iNode) return true; // если дошли до конца списка — сортировка завершена
        g.phase = PhaseMove; // оставляем фазу перемещения для следующего шага
        return false; // сортировка продолжается
    }

    if (g.phase == PhaseAction) { // фаза 2: сравниваем соседние узлы и при необходимости меняем значения
        Node* prev = prevNode(g.head, g.jNode); // повторно находим узел слева от jNode
        if (!prev) { // если левого соседа нет (jNode уже в начале списка)
            g.iNode = g.iNode->next; // переходим к следующему внешнему элементу
            g.jNode = nullptr; // сбрасываем jNode
            g.innerStarted = false; // сбрасываем флаг внутреннего прохода
            g.comparing1 = g.comparing2 = nullptr; // очищаем подсветку сравнения
            g.phase = PhaseMove; // возвращаемся к фазе перемещения
            return !g.iNode; // возвращаем true, если список полностью пройден
        }

        g.comparisons++; // увеличиваем счётчик выполненных сравнений
        if (prev->value > g.jNode->value) { // если левый элемент больше текущего — нарушен порядок
            std::swap(prev->value, g.jNode->value); // меняем значения узлов местами (без перепривязки указателей)
            g.swaps++; // увеличиваем счётчик обменов
            g.jNode = prev; // продолжаем «проталкивать» элемент влево (на следующем шаге проверим его левее)
        } else {
            // Элемент на своём месте в отсортированном префиксе
            g.iNode = g.iNode->next; // переходим к следующему элементу в несортированной части
            g.jNode = nullptr; // сбрасываем jNode
            g.innerStarted = false; // сбрасываем флаг перед новым внешним проходом
            if (!g.iNode) { // если дошли до конца списка
                g.comparing1 = g.comparing2 = nullptr; // очищаем подсветку
                return true; // сигнализируем onTimer о завершении сортировки
            }
        }

        g.comparing1 = g.comparing2 = nullptr; // сбрасываем указатели подсветки после шага
        g.phase = PhaseMove; // возвращаем конечный автомат в фазу PhaseMove
        return false; // сортировка ещё не завершена
    }

    return false; // запасной возврат для прочих фаз
}

// ============================================================
//                   Рисуем bars
// ============================================================

void drawBars(QPainter &p, int w, int h)
{
    p.fillRect(0, 0, w, h, QColor(24, 24, 30));

    if (!g.head || g.size == 0) return;

    int gap = 3;
    int barW = (w - 24) / g.size - gap;
    if (barW < 6) barW = 6;//минимум

    int maxH = h - 52;
    int x = 12;

    bool blinkOn = (g.blinkLeft % 2 == 1);//для другого цвета мигания

    for (Node* node = g.head; node; node = node->next) {
        int barH = (node->value * maxH) / g.maxValue;
        if (barH < 4) barH = 4;//минимум
        int y = h - barH - 32;

        QColor color(55, 140, 210);

        if (node == g.jNode)
            color = QColor(240, 190, 40);

        if (node == g.iNode)
            color = QColor(45, 185, 85);

        if (node == g.comparing1 || node == g.comparing2) {
            if (g.phase == PhaseBlink && g.blinkLeft > 0)
                color = blinkOn ? QColor(255, 65, 65) : QColor(90, 30, 30);//if else
            else
                color = QColor(230, 60, 60);
        }

        p.setBrush(color);//?
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(x, y, barW, barH, 4, 4);

        p.setPen(QColor(220, 220, 220));
        p.setFont(QFont("Segoe UI", 9));
        p.drawText(x - 1, h - 24, barW + 2, 18,
                   Qt::AlignHCenter | Qt::AlignTop,
                   QString::number(node->value));

        x += barW + gap;
    }

    p.setPen(QColor(160, 160, 160));
    p.setFont(QFont("Segoe UI", 10));
    p.drawText(12, 18, "Зелёный = i (внешний)    Жёлтый = j (внутренний)    Красный + мигание = сравнение");
}

// ============================================================
//                    Виджеты интерфейса
// ============================================================

class Canvas : public QWidget//?
{
    Q_OBJECT
public:
    explicit Canvas(QWidget *parent = nullptr) : QWidget(parent) {
        setMinimumHeight(330);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        drawBars(p, width(), height());
    }
};

// Конструирование MainWindow и первичная генерация
class MainWindow : public QWidget
{
    Q_OBJECT
public:
    MainWindow(QWidget *parent = nullptr) : QWidget(parent)//вызывает конструктор базового класса QWidget, передавая ему "родительский" указатель parent ???
    {
        //setWindowTitle(...) и resize(960, 660) задают заголовок окна и его стартовый размер в пикселях.
        setWindowTitle("Визуализация сортировок — наглядные индексы (Qt 5.15)");
        resize(960, 660);

        // Создаются элементы управления через new  (это оператор динамического выделения памяти в C++)
        // Настройка параметров: addItem наполняет выпадающие списки; setRange / setValue / setPrefix задают границы и формат чисел в QSpinBox; Qt::Horizontal и setMinimumWidth(150) настраивают слайдер; setStyleSheet задаёт стиль строки статистики.
        comboAlgo = new QComboBox;// Вызывает конструктор (будут заданы параметры объекту) этого объекта (например, QPushButton() или Canvas()), чтобы он сразу был в рабочем состоянии, и возвращает указатель на него
        comboAlgo->addItem("Bubble Sort");
        comboAlgo->addItem("Insertion Sort");

        comboType = new QComboBox;
        comboType->addItem("Случайный");
        comboType->addItem("Обратный порядок");
        comboType->addItem("Почти отсортированный");
        comboType->addItem("Мало уникальных");

        spinMin = new QSpinBox;
        spinMin->setRange(1, 999);
        spinMin->setValue(5);
        spinMin->setPrefix("от ");

        spinMax = new QSpinBox;
        spinMax->setRange(1, 999);
        spinMax->setValue(99);
        spinMax->setPrefix("до ");

        btnGenerate = new QPushButton("Сгенерировать");

        sliderSpeed = new QSlider(Qt::Horizontal);
        sliderSpeed->setRange(50, 800);
        sliderSpeed->setValue(220);
        sliderSpeed->setMinimumWidth(150);
        lblSpeed = new QLabel("220 мс");

        btnStart = new QPushButton("Старт");
        btnPause = new QPushButton("Пауза");
        btnReset = new QPushButton("Сброс");

        statsLabel = new QLabel;
        //шрифт и цвет текста, отступы виджета
        statsLabel->setStyleSheet("font-size: 14px; color: #e0e0e0; padding: 4px;");

        canvas = new Canvas;

        //информация 1й верхней строчки
        QHBoxLayout *row1 = new QHBoxLayout;
        row1->addWidget(new QLabel("Алгоритм:"));
        row1->addWidget(comboAlgo);
        row1->addSpacing(12);//отступы
        row1->addWidget(new QLabel("Тип:"));
        row1->addWidget(comboType);
        row1->addSpacing(8);
        row1->addWidget(spinMin);
        row1->addWidget(spinMax);
        row1->addWidget(btnGenerate);
        row1->addStretch();//кнопки (есть свои мин размеры) прижимаются к левому краю, не растягиваясь на всю строку

        //информация 2й верхней строчки
        QHBoxLayout *row2 = new QHBoxLayout;
        row2->addWidget(new QLabel("Скорость:"));
        row2->addWidget(sliderSpeed);
        row2->addWidget(lblSpeed);
        row2->addSpacing(20);
        row2->addWidget(btnStart);
        row2->addWidget(btnPause);
        row2->addWidget(btnReset);
        row2->addStretch();

        // this (экземпляр MainWindow) layout привязан к окну, он берёт под контроль геометрию всего окна и автоматически наследует его жизненный цикл (удаляется вместе с окном)
        QVBoxLayout *mainLay = new QVBoxLayout(this);
        mainLay->addLayout(row1);
        mainLay->addLayout(row2);
        mainLay->addWidget(statsLabel);//текст статистики сортировок
        // stretch factor = 1 (коэффициент растяжения по вертикали) - изменяется при растяжении окна
        mainLay->addWidget(canvas, 1);//холст для полос списка

        // Этот блок создаёт метроном (по тикам) анимации (QTimer) и подключает все события интерфейса
        timer = new QTimer(this);// удалится автоматически после закрытия mainwindow

        // connect(отправитель(что-то происходит), &КлассОтправителя::сигнал(при каком-то событии), получатель(реагирует), &КлассПолучателя::слот(вызываемый метод));
        connect(timer, &QTimer::timeout, this, &MainWindow::onTimer);//при остановке перестает выполнять команду

        //все что нажмет/введет пользователь обработается здесь (см ниже)
        connect(btnStart,    &QPushButton::clicked, this, &MainWindow::onStart);
        connect(btnPause,    &QPushButton::clicked, this, &MainWindow::onPause);
        connect(btnReset,    &QPushButton::clicked, this, &MainWindow::onReset);
        connect(btnGenerate, &QPushButton::clicked, this, &MainWindow::onGenerate);
        connect(comboAlgo,   QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, &MainWindow::onAlgoChanged);//смена алгоритма
        connect(sliderSpeed, &QSlider::valueChanged, this, &MainWindow::onSpeedChanged);//движение полузнка скорости (в окне)

        // начальные значения для 1го кадра
        g.head = nullptr;
        g.genMin = 5;
        g.genMax = 99;
        g.arrayType = 0;
        g.speedMs = 220;
        g.algo = 0;

        generateNewData();// запускает генерацию массива ??
        resetAlgorithmState();// приводит курсоры, счётчики и фазы к началу алгоритма
        updateStats();// собирает строку статистики через QString(...)
        canvas->update();// ставит в очередь перерисовку холста; при обработке paintEvent вызывается drawBars(p, width(), height())
    }

    ~MainWindow() { clearList(&(g.head)); }
    //Ввод данных пользователем и генерация списка
private slots:
    //один тик
    void onTimer()
    {
        if (!g.running || g.finished) return;//сортировка на паузе/закончена - ничего не делаем

        // ----- Фаза мигания -----
        if (g.phase == PhaseBlink) {
            if (g.blinkLeft > 0) {
                g.blinkLeft--;
                canvas->update();
                return;
            }
            // Мигание закончилось → переходим к действию
            g.phase = PhaseAction;
            // сразу выполняем действие в этом же тике (поэтому не пишем return)
        }

        // ----- Движение индексов или действие -----
        bool done = false;//флаг завершенности сортировки

        switch (g.algo) {//g.algo проверяется на совпадение с 0
        case 0: done = stepBubble();     break;// выход из блока switch
        case 1: done = stepInsertion();  break;
        }

        //обновить текстовую информацию окна
        updateStats();
        canvas->update();//поставить перерисовку холста в очередь

        if (done) {// сортировка выполнена
            g.finished = true;
            g.running  = false;
            timer->stop();
            btnStart->setText("Старт");
            statsLabel->setText(statsLabel->text() + "   Готово");
        }
    }

    //старт - запуск
    void onStart()
    {
        if (g.finished) {//сортировка готова
            resetAlgorithmState();//значения исходные
            canvas->update();//обновит холст с отсортированным списком на неотсортированный
        }
        g.running  = true;
        g.finished = false;
        timer->start(g.speedMs);//период таймер с интервалом speedMs (220мс)
        btnStart->setText("Идёт...");
    }

    void onPause()
    {
        if (!g.running) return;//следующая подряд пауза ничего не сделает
        g.running = false;
        timer->stop();//пауза onTImer и смена {идет.. -> старт}
        btnStart->setText("Старт");
    }

    void onReset()
    {
        timer->stop();//остановка таймера
        generateNewData();
        resetAlgorithmState();
        updateStats();
        canvas->update();
        btnStart->setText("Старт");
    }

    void onGenerate()
    {
        timer->stop();
        //пользователь вводит диапазон и тип упорядочения
        g.genMin    = spinMin->value();
        g.genMax    = spinMax->value();
        g.arrayType = comboType->currentIndex();
        //в этом случае нужно сделать перезапуск, но будет лишнее выполнение timer->stop()
        generateNewData();// generateNewData() → createArray() → buildListFromArray()
        resetAlgorithmState();
        updateStats();
        canvas->update();
        btnStart->setText("Старт");
    }

    void onAlgoChanged(int index)
    {
        g.algo = index;
        onReset();//"перезапуск"
    }

    void onSpeedChanged(int value)
    {
        g.speedMs = value;
        lblSpeed->setText(QString("%1 мс").arg(value));
        if (g.running)
            timer->setInterval(value);
    }

private:
    void updateStats()
    {
        // Ответ: Объявляем массив названий алгоритмов для строки статистики, индексируемый g.algo
        const char* names[] = {"Bubble", "Insertion"};

        // собрать актуальные цифры из глобальной структуры g и записать их в текстовую метку statsLabel над холстом
        statsLabel->setText(//Обновляет текст виджета
            QString("[%1]   Сравнений: %2    Обменов: %3    Элементов: %4")
                .arg(names[g.algo])
                .arg(g.comparisons)
                .arg(g.swaps)
                .arg(g.size));
    }

    //поля класса MainWindow
    //(private)внешний код не должен напрямую трогать btnStart, timer или sliderSpeed, а должен общаться с окном только через его публичный интерфейс (конструктор, методы, сигналы)
    QComboBox   *comboAlgo;
    QComboBox   *comboType;
    QSpinBox    *spinMin;
    QSpinBox    *spinMax;
    QPushButton *btnGenerate;
    QSlider     *sliderSpeed;
    QLabel      *lblSpeed;
    QPushButton *btnStart;
    QPushButton *btnPause;
    QPushButton *btnReset;
    QLabel      *statsLabel;
    Canvas      *canvas;
    QTimer      *timer;
};
// старт программы
int main(int argc, char *argv[])// argc — сколько строк передали при запуске программы.argv — сами строки (первая обычно путь к .exe, дальше — флаги).app(argc, argv);// Qt забирает себе системные флаги (например, масштабирование DPI, стиль или платформенные параметры)
{
    QApplication app(argc, argv);//  Qt забирает себе системные флаги (например, масштабирование DPI, стиль или платформенные параметры)
    app.setStyle("Fusion");// задаёт кроссплатформенную тему оформления

    MainWindow w;// конструирует главное окно
    w.show();// делает окно видимым и ставит в очередь первичную отрисовку

    return app.exec();// запускает главный цикл событий Qt (event loop)
}

#include "main.moc"
