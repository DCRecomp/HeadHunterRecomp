// SPDX-License-Identifier: MIT
// Textos do menu do jogo (settings_menu), uma coluna por idioma na ordem de kGameLanguages (language_settings.h).
// Escritos para este projeto (nao vem do disco); so o portugues e o ingles foram revisados por quem fala o idioma: os outros
// foram feitos por IA. "{}" = o nome do botao.
#pragma once
#include "language_settings.h"

namespace hh {

// clang-format off
//   id            ingles, alemao, frances, espanhol, portugues, russo, japones, chines
#define HH_MENU_TEXTS(X) \
    X(NotSaved, "Not saved: ", "Nicht gespeichert: ", "Non enregistré : ", "No se guardó: ", "Não foi salvo: ", "Не сохранено: ", "保存できませんでした：", "未保存：") \
    X(TriggersOnly, "The triggers only work for L and R.", "Die Schultertasten gelten nur für L und R.", "Les gâchettes ne servent que pour L et R.", "Los gatillos solo sirven para L y R.", "Os gatilhos só servem para L e R.", "Курки можно назначить только на L и R.", "トリガーはLとRにのみ割り当てられます。", "扳机键只能用于 L 和 R。") \
    X(BadKey, "That key can't be used.", "Diese Taste kann nicht verwendet werden.", "Cette touche ne peut pas être utilisée.", "Esa tecla no se puede usar.", "Essa tecla não pode ser usada.", "Эту клавишу нельзя использовать.", "そのキーは使えません。", "该按键无法使用。") \
    X(PadUp, "D-pad up", "Steuerkreuz hoch", "Croix haut", "Cruceta arriba", "Direcional para cima", "Крестовина вверх", "方向ボタン上", "方向键上") \
    X(PadDown, "D-pad down", "Steuerkreuz runter", "Croix bas", "Cruceta abajo", "Direcional para baixo", "Крестовина вниз", "方向ボタン下", "方向键下") \
    X(PadLeft, "D-pad left", "Steuerkreuz links", "Croix gauche", "Cruceta izquierda", "Direcional para a esquerda", "Крестовина влево", "方向ボタン左", "方向键左") \
    X(PadRight, "D-pad right", "Steuerkreuz rechts", "Croix droite", "Cruceta derecha", "Direcional para a direita", "Крестовина вправо", "方向ボタン右", "方向键右") \
    X(StickUp, "Analog stick up", "Analogstick hoch", "Stick haut", "Palanca arriba", "Analógico para cima", "Стик вверх", "スティック上", "摇杆上") \
    X(StickDown, "Analog stick down", "Analogstick runter", "Stick bas", "Palanca abajo", "Analógico para baixo", "Стик вниз", "スティック下", "摇杆下") \
    X(StickLeft, "Analog stick left", "Analogstick links", "Stick gauche", "Palanca izquierda", "Analógico para a esquerda", "Стик влево", "スティック左", "摇杆左") \
    X(StickRight, "Analog stick right", "Analogstick rechts", "Stick droite", "Palanca derecha", "Analógico para a direita", "Стик вправо", "スティック右", "摇杆右") \
    X(TriggerL, "L trigger", "Schultertaste L", "Gâchette L", "Gatillo L", "Gatilho L", "Курок L", "Lトリガー", "L 扳机键") \
    X(TriggerR, "R trigger", "Schultertaste R", "Gâchette R", "Gatillo R", "Gatilho R", "Курок R", "Rトリガー", "R 扳机键") \
    X(Button, "Button {}", "Taste {}", "Bouton {}", "Botón {}", "Botão {}", "Кнопка {}", "{}ボタン", "{} 键") \
    X(ArrowUp, "Up arrow", "Pfeil hoch", "Flèche haut", "Flecha arriba", "Seta cima", "Стрелка вверх", "↑キー", "上箭头") \
    X(ArrowDown, "Down arrow", "Pfeil runter", "Flèche bas", "Flecha abajo", "Seta baixo", "Стрелка вниз", "↓キー", "下箭头") \
    X(ArrowLeft, "Left arrow", "Pfeil links", "Flèche gauche", "Flecha izquierda", "Seta esquerda", "Стрелка влево", "←キー", "左箭头") \
    X(ArrowRight, "Right arrow", "Pfeil rechts", "Flèche droite", "Flecha derecha", "Seta direita", "Стрелка вправо", "→キー", "右箭头") \
    X(Space, "Space", "Leertaste", "Espace", "Espacio", "Espaço", "Пробел", "スペース", "空格") \
    X(Paused, "Game paused", "Spiel pausiert", "Jeu en pause", "Juego en pausa", "Jogo em pausa", "Пауза", "ポーズ中", "游戏已暂停") \
    X(Controller, "Controller", "Controller", "Manette", "Mando", "Controle", "Геймпад", "コントローラー", "手柄") \
    X(Keyboard, "Keyboard", "Tastatur", "Clavier", "Teclado", "Teclado", "Клавиатура", "キーボード", "键盘") \
    X(Continue, "Continue", "Fortsetzen", "Continuer", "Continuar", "Continuar", "Продолжить", "続ける", "继续") \
    X(DisplayMode, "Display mode", "Anzeigemodus", "Mode d'affichage", "Modo de pantalla", "Modo de tela", "Режим экрана", "画面モード", "显示模式") \
    X(Fullscreen, "Borderless fullscreen", "Vollbild ohne Rahmen", "Plein écran sans bordure", "Pantalla completa sin bordes", "Tela cheia sem borda", "Полный экран без рамки", "ボーダーレス全画面", "无边框全屏") \
    X(Windowed, "Windowed", "Fenster", "Fenêtré", "Ventana", "Janela", "Окно", "ウィンドウ", "窗口") \
    X(On, "On", "An", "Activé", "Activado", "Ligado", "Вкл.", "オン", "开") \
    X(Off, "Off", "Aus", "Désactivé", "Desactivado", "Desligado", "Выкл.", "オフ", "关") \
    X(Resolution, "Internal resolution", "Interne Auflösung", "Résolution interne", "Resolución interna", "Resolução interna", "Внутреннее разрешение", "内部解像度", "内部分辨率") \
    X(AfterRestart, " (after restart)", " (nach Neustart)", " (au redémarrage)", " (al reiniciar)", " (ao reabrir)", " (после перезапуска)", "（再起動後）", "（重启后）") \
    X(Language, "Game language", "Spielsprache", "Langue du jeu", "Idioma del juego", "Idioma do jogo", "Язык игры", "ゲームの言語", "游戏语言") \
    X(Quit, "Quit to desktop", "Zum Desktop beenden", "Quitter vers le bureau", "Salir al escritorio", "Sair para a área de trabalho", "Выйти на рабочий стол", "デスクトップに戻る", "退出到桌面") \
    X(Restore, "Restore defaults", "Standard wiederherstellen", "Rétablir par défaut", "Restaurar valores", "Restaurar o padrão", "Сбросить настройки", "初期設定に戻す", "恢复默认") \
    X(Back, "Back", "Zurück", "Retour", "Volver", "Voltar", "Назад", "戻る", "返回") \
    X(PressKey, "Press the new key. ESC cancels.", "Neue Taste drücken. ESC bricht ab.", "Appuyez sur la nouvelle touche. ÉCHAP annule.", "Pulsa la nueva tecla. ESC cancela.", "Aperte a nova tecla. ESC cancela.", "Нажмите новую клавишу. ESC — отмена.", "新しいキーを押してください。ESCで取り消し。", "请按下新的按键。ESC 取消。") \
    X(PressButton, "Press the new controller button. ESC cancels.", "Neue Controllertaste drücken. ESC bricht ab.", "Appuyez sur le nouveau bouton de la manette. ÉCHAP annule.", "Pulsa el nuevo botón del mando. ESC cancela.", "Aperte o novo botão do controle. ESC cancela.", "Нажмите новую кнопку геймпада. ESC — отмена.", "コントローラーの新しいボタンを押してください。ESCで取り消し。", "请按下手柄上的新按键。ESC 取消。") \
    X(ConfirmQuit, "Progress not saved in the game will be lost. Select again to quit.", "Nicht im Spiel gespeicherter Fortschritt geht verloren. Zum Beenden erneut auswählen.", "La progression non sauvegardée dans le jeu sera perdue. Sélectionnez à nouveau pour quitter.", "Se perderá lo que no hayas guardado en el juego. Selecciona otra vez para salir.", "O que não foi salvo no jogo será perdido. Confirme de novo para sair.", "Несохранённый в игре прогресс будет потерян. Выберите ещё раз, чтобы выйти.", "ゲーム内でセーブしていない進行状況は失われます。終了するにはもう一度選択してください。", "未在游戏中保存的进度将会丢失。再次选择即可退出。") \
    X(Forced, "A launch option sets this value.", "Eine Startoption legt diesen Wert fest.", "Une option de lancement fixe cette valeur.", "Una opción de inicio fija este valor.", "Uma opção na abertura do jogo define este valor.", "Это значение задано параметром запуска.", "この値は起動オプションで指定されています。", "该值由启动选项指定。") \
    X(ForcedForNow, "A launch option sets this value. Your change lasts until you close the game.", "Eine Startoption legt diesen Wert fest. Deine Änderung gilt bis zum Beenden des Spiels.", "Une option de lancement fixe cette valeur. Votre choix dure jusqu'à la fermeture du jeu.", "Una opción de inicio fija este valor. Tu cambio dura hasta cerrar el juego.", "Uma opção na abertura do jogo define este valor. A troca vale até fechar.", "Это значение задано параметром запуска. Изменение действует до закрытия игры.", "この値は起動オプションで指定されています。変更はゲームを終了するまで有効です。", "该值由启动选项指定。更改在关闭游戏前有效。") \
    X(HelpResolution, "More 3D detail. Applies the next time you start the game.", "Mehr 3D-Details. Gilt ab dem nächsten Spielstart.", "Plus de détails en 3D. Prend effet au prochain lancement du jeu.", "Más detalle en 3D. Se aplica la próxima vez que abras el juego.", "Mais detalhe no 3D. Vale na próxima vez que abrir o jogo.", "Больше деталей в 3D. Вступит в силу при следующем запуске игры.", "3Dがより精細になります。次回の起動時に反映されます。", "提升 3D 细节。下次启动游戏时生效。") \
    X(NeedsVulkan, "Needs the Vulkan renderer.", "Benötigt den Vulkan-Renderer.", "Nécessite le rendu Vulkan.", "Necesita el renderizador Vulkan.", "Precisa do render por Vulkan.", "Требуется рендеринг через Vulkan.", "Vulkanでの描画が必要です。", "需要 Vulkan 渲染。") \
    X(HelpLanguage, "Text and menus. Voices stay in English. Applies the next time you start the game.", "Texte und Menüs. Die Stimmen bleiben auf Englisch. Gilt ab dem nächsten Spielstart.", "Textes et menus. Les voix restent en anglais. Prend effet au prochain lancement du jeu.", "Textos y menús. Las voces siguen en inglés. Se aplica la próxima vez que abras el juego.", "Textos e menus. As vozes continuam em inglês. Vale na próxima vez que abrir o jogo.", "Тексты и меню. Озвучка остаётся на английском. Вступит в силу при следующем запуске игры.", "テキストとメニューの言語です。音声は英語のままです。次回の起動時に反映されます。", "文本和菜单的语言。语音仍为英语。下次启动游戏时生效。") \
    X(HelpLanguagePack, "Text and menus, translated by AI and not reviewed yet. Voices stay in English. Applies the next time you start the game.", "Texte und Menüs, von KI übersetzt und noch nicht geprüft. Stimmen auf Englisch. Gilt ab dem nächsten Spielstart.", "Textes et menus traduits par IA, pas encore relus. Voix en anglais. Prend effet au prochain lancement du jeu.", "Textos y menús traducidos por IA, aún sin revisar. Voces en inglés. Se aplica la próxima vez que abras el juego.", "Textos e menus traduzidos por IA, ainda sem revisão. Vozes em inglês. Vale na próxima vez que abrir o jogo.", "Перевод выполнен ИИ и ещё не проверен. Озвучка на английском. Вступит в силу при следующем запуске игры.", "AIによる翻訳で、まだ確認されていません。音声は英語のままです。次回の起動時に反映されます。", "文本和菜单由 AI 翻译，尚未校对。语音仍为英语。下次启动游戏时生效。") \
    X(HelpVsync, "Prevents tearing. Doesn't change the game speed.", "Verhindert Bildrisse. Ändert die Spielgeschwindigkeit nicht.", "Évite les déchirures d'image. Ne change pas la vitesse du jeu.", "Evita cortes en la imagen. No cambia la velocidad del juego.", "Evita cortes na imagem. Não muda a velocidade do jogo.", "Убирает разрывы изображения. Не влияет на скорость игры.", "画面のずれを防ぎます。ゲームの速度は変わりません。", "防止画面撕裂。不会改变游戏速度。") \
    X(HelpControls, "Change the buttons.", "Tasten ändern.", "Changer les commandes.", "Cambia los botones.", "Troca os botões.", "Изменить кнопки.", "ボタンの割り当てを変更します。", "更改按键。") \
    X(NotInReplay, "Not available during a replay.", "Während einer Wiedergabe nicht verfügbar.", "Indisponible pendant une relecture.", "No disponible durante una reproducción.", "Indisponível durante uma reprodução.", "Недоступно во время воспроизведения.", "リプレイ中は使用できません。", "回放期间不可用。") \
    X(HelpAction, "Enter or A changes it. If it's already in use, the two actions swap.", "Enter oder A ändert die Belegung. Ist sie schon vergeben, tauschen die beiden Aktionen.", "Entrée ou A pour changer. Si elle est déjà utilisée, les deux actions s'échangent.", "Intro o A lo cambia. Si ya está en uso, las dos acciones se intercambian.", "Enter ou A troca. Se já estiver em uso, as duas ações trocam entre si.", "Enter или A — изменить. Если уже занято, действия поменяются местами.", "EnterまたはAで変更します。すでに使用中の場合は、二つの操作が入れ替わります。", "按 Enter 或 A 更改。如果已被占用，两个操作会互换。") \
    X(HelpMove, "Arrows or D-pad move, Enter or A selects, ESC or B goes back.", "Pfeiltasten oder Steuerkreuz bewegen, Enter oder A wählt, ESC oder B geht zurück.", "Flèches ou croix : déplacer. Entrée ou A : choisir. Échap ou B : retour.", "Flechas o cruceta mueven, Intro o A elige, ESC o B vuelve.", "Setas ou direcional movem, Enter ou A escolhe, ESC ou B volta.", "Стрелки или крестовина — перемещение, Enter или A — выбор, ESC или B — назад.", "矢印キーか方向ボタンで移動、EnterかAで決定、ESCかBで戻ります。", "方向键移动，Enter 或 A 选择，ESC 或 B 返回。")
// clang-format on

enum class MenuText {
#define X(id, ...) id,
    HH_MENU_TEXTS(X)
#undef X
};

inline constexpr const char* kMenuTexts[][std::size(kGameLanguages)] = {
#define X(id, ...) {__VA_ARGS__},
    HH_MENU_TEXTS(X)
#undef X
};

constexpr const char* menu_text(MenuText t, size_t language) { return kMenuTexts[size_t(t)][language]; }

} // namespace hh
