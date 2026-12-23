// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#include "PluginEditor.h"
using namespace jpk::flat;

namespace
{
const char* kStepEn[6]  { "HOME NOTE", "LAST NOTE", "DRONE", "SCALE", "MAJOR / MINOR", "LOOK-ALIKES" };
const char* kStepJa[6]  { "ホームノート", "最後の音", "ドローン", "スケール", "長調か短調か", "間違えやすいキー" };
const char* kBodyJa[6] {
    "曲が落ち着く音を探します。何度も戻ってくる音や、長く伸びる音が候補です。ROLL の明るい段と右の合計バーが手がかりです。",
    "曲やフレーズの最後の音は、多くの場合トニックです。最初の音より最後の音のほうが当てになります。ただし3度や5度で終わる曲もあります。",
    "候補の音を低く鳴らし続けて曲を聴きます。長い音がきれいに溶ければ正解に近く、濁るなら別のキーです。DRONE ボタンで鳴らせます。",
    "曲で使われる音を集めて、全部を含むキーを探します。使う音が少ないほど候補は多く残ります。ROLL の合計バーで使われる音が分かります。",
    "トニックの4半音上（長3度）なら長調、3半音上（短3度）なら短調です。両方を聴き比べて選びます。TOUR で例を聴けます。",
    "平行調は音が同じで、中心だけが違います。同主調はトニックが同じで、第3音だけが違います。CHECK のあとに候補を示します。" };
const char* kBodyEn[6] {
    "Look for the note where the music feels at rest. Notes that keep coming back or are held long are candidates. The bright rows of ROLL and the bars on the right help.",
    "The last note of a song or phrase is usually the tonic. It is more reliable than the first note, but some songs end on the 3rd or 5th.",
    "Hold the candidate note low and listen. If the long notes melt into it, you are close; if they clash, try another key. The DRONE button plays it.",
    "Collect the notes the music uses and find the keys that contain them all. The fewer notes, the more keys remain. The bars on the right show what is used.",
    "4 semitones above the tonic (major 3rd) means major, 3 semitones (minor 3rd) means minor. Compare both by ear. TOUR plays an example.",
    "Relative keys share notes and differ in the centre. Parallel keys share the tonic and differ in the 3rd. Candidates appear after CHECK." };
}

KeyFinderView::KeyFinderView (KeyFinderProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    zoom.setLookAndFeel (&lnf);
    for (auto* c : std::initializer_list<juce::Component*> { &demoBtn, &trackBtn, &autoBtn, &tourBtn, &langBtn, &helpBtn, &majBtn, &minBtn, &checkBtn, &revealBtn, &playBtn, &newBtn, &droneBtn, &hintBtn, &autoHintBtn })
        addAndMakeVisible (*c);
    for (int i = 0; i < 12; ++i)
    {
        tonicBtn[i].setButtonText (csn::pcName (i, false)); tonicBtn[i].setTracking (0.02f); addAndMakeVisible (tonicBtn[i]);
        tonicBtn[i].onClick = [this, i] { proc.setAnsTonic (proc.ansTonic() == i ? -1 : i); proc.setChecked (false); syncButtons(); };
    }
    addAndMakeVisible (zoom); addAndMakeVisible (credit); addAndMakeVisible (help);
    help.setInterceptsMouseClicks (false, false);
    help.isOn = [this] { return helpOn; }; help.isJa = [this] { return ja(); };
    autoBtn.setClickingTogglesState (true); droneBtn.setClickingTogglesState (true);
    autoAtt = std::make_unique<BA> (proc.apvts, pid::autoSrc, autoBtn);
    droneAtt = std::make_unique<BA> (proc.apvts, pid::drone, droneBtn);
    demoBtn.onClick = [this] { if (auto* q = proc.apvts.getParameter (pid::src)) q->setValueNotifyingHost (0.0f); syncButtons(); };
    trackBtn.onClick = [this] { if (auto* q = proc.apvts.getParameter (pid::src)) q->setValueNotifyingHost (1.0f); proc.stopAll(); syncButtons(); };
    tourBtn.onClick = [this] { if (proc.isTour()) proc.stopAll(); else { if (auto* q = proc.apvts.getParameter (pid::src)) q->setValueNotifyingHost (0.0f); proc.startTour(); } syncButtons(); };
    langBtn.onClick = [this] { proc.setJapanese (! proc.isJapanese()); syncButtons(); repaint(); };
    helpBtn.onClick = [this] { helpOn = ! helpOn; syncButtons(); };
    majBtn.onClick = [this] { proc.setAnsMode (proc.ansMode() == 0 ? -1 : 0); proc.setChecked (false); syncButtons(); };
    minBtn.onClick = [this] { proc.setAnsMode (proc.ansMode() == 1 ? -1 : 1); proc.setChecked (false); syncButtons(); };
    checkBtn.onClick = [this] { doCheck(); };
    revealBtn.onClick = [this] { proc.setRevealed (true); proc.setChecked (true); repaint(); };
    newBtn.onClick = [this] { proc.apvts.getParameter (pid::src)->setValueNotifyingHost (0.0f); proc.newQuestion(); manualFocus = -1; syncButtons(); };
    playBtn.onClick = [this] { if (proc.trackSource()) return; if (proc.isTour()) { proc.stopAll(); } else proc.player.setRunning (! proc.player.isRunning()); syncButtons(); };
    hintBtn.onClick = [this] { proc.setHints (proc.hints() + 1); manualFocus = -1; repaint(); };
    autoHintBtn.setClickingTogglesState (false);
    autoHintBtn.onClick = [this] { proc.setAutoHint (! proc.autoHint()); syncButtons(); };

    auto U = [] (const char* s) { return juce::String::fromUTF8 (s); };
    help.attach (demoBtn, "DEMO", U ("内蔵の問題メロディを入力にします。16曲を移調して出題します。"), U ("Use the built-in question melody as the input. 16 melodies, transposed."));
    help.attach (trackBtn, "TRACK", U ("DAW のトラックの音を入力にします。キーの推定が常に表示されます。"), U ("Use the DAW track as the input. The key estimate is always shown."));
    help.attach (autoBtn, "AUTO", U ("DAW を再生すると自動で TRACK に切り替わります。"), U ("When the DAW starts playing it switches to TRACK."));
    help.attach (tourBtn, "TOUR", U ("6つの判別方法を、音と画面で自動で順に見せます。操作は要りません。"), U ("Walks through the 6 methods with sound and screen, by itself. No operation needed."));
    help.attach (langBtn, "JA / EN", U ("問題・解説・判定コメントの言語を切り替えます。"), U ("Switch the language of questions, explanations and comments."));
    help.attach (helpBtn, "HELP", U ("このヘルプ表示のオン／オフ。"), U ("Turn these hover tips on or off."));
    help.attach (majBtn, "MAJOR", U ("長調として答えます。"), U ("Answer: major key."));
    help.attach (minBtn, "MINOR", U ("短調として答えます。"), U ("Answer: minor key."));
    help.attach (checkBtn, "CHECK", U ("答えを採点します。DEMO では正解と比べ、TRACK では推定と比べます。"), U ("Check your answer: against the right answer in DEMO, against the estimate in TRACK."));
    help.attach (revealBtn, "REVEAL", U ("答えを見ます。"), U ("Show the answer."));
    help.attach (playBtn, [this] { return juce::String (proc.player.isRunning() ? "STOP" : "PLAY"); }, U ("問題メロディの再生／停止。ループします。"), U ("Play or stop the question melody. It loops."));
    help.attach (newBtn, "NEW", U ("新しい問題を出します。"), U ("A new question."));
    help.attach (droneBtn, "DRONE", U ("あなたが選んだトニックを低く鳴らし続けます。メロディが溶ければ正解に近いです。鳴っている間は解析が止まります。"), U ("Holds your tonic low. If the melody melts into it you are close. Analysis pauses while it sounds."));
    help.attach (hintBtn, "HINT", U ("ヒントを1つ開きます（最大6つ）。判別の手順が順に出ます。"), U ("Open one more hint (up to 6). The steps appear in order."));
    help.attach (autoHintBtn, "AUTO HINT", U ("メロディが1周するたびに、ヒントを自動で1つ開きます。"), U ("Opens one hint by itself each time the melody loops."));

    syncButtons();
    startTimerHz (30);
}
KeyFinderView::~KeyFinderView() { stopTimer(); setLookAndFeel (nullptr); zoom.setLookAndFeel (nullptr); }

void KeyFinderView::syncButtons()
{
    const bool track = proc.trackSource();
    demoBtn.setToggleState (! track, juce::dontSendNotification); trackBtn.setToggleState (track, juce::dontSendNotification);
    tourBtn.setToggleState (proc.isTour(), juce::dontSendNotification);
    langBtn.setButtonText (proc.isJapanese() ? "EN" : "JA"); helpBtn.setToggleState (helpOn, juce::dontSendNotification);
    for (int i = 0; i < 12; ++i) tonicBtn[i].setToggleState (proc.ansTonic() == i, juce::dontSendNotification);
    majBtn.setToggleState (proc.ansMode() == 0, juce::dontSendNotification); minBtn.setToggleState (proc.ansMode() == 1, juce::dontSendNotification);
    autoHintBtn.setToggleState (proc.autoHint(), juce::dontSendNotification);
    const bool run = proc.player.isRunning();
    playBtn.setIcon (run ? FB::Icon::Stop : FB::Icon::Play); playBtn.setSmallCaption (run ? "STOP" : "PLAY"); playBtn.setEnabled (! track);
    newBtn.setEnabled (! track); revealBtn.setEnabled (! track);
    checkBtn.setEnabled (proc.ansTonic() >= 0 && proc.ansMode() >= 0);
    hintBtn.setEnabled (proc.hints() < 6);
    repaint();
}

void KeyFinderView::resized()
{
    const int M = dim::outerX, G = 12;
    barArea = { M, dim::outerTop, kW - 2 * M, dim::barH };
    taskArea = { M, barArea.getBottom() + 8, kW - 2 * M, 30 };
    const int top = taskArea.getBottom() + 8, dockH = 190, colH = kH - 24 - 20 - dockH - G - top;
    answerArea = { M, top, 290, colH };
    hintArea = { kW - M - 300, top, 300, colH };
    rollArea = { answerArea.getRight() + G, top, hintArea.getX() - G - (answerArea.getRight() + G), colH };
    dockArea = { M, top + colH + G, kW - 2 * M, dockH };
    credit.setBounds (kW - M - 300, kH - 24 - 4, 300, 20);

    // top bar
    int x = barArea.getRight() - 8; const int by = barArea.getY() + 6, bh = 32;
    auto put = [&] (juce::Component& c, int w) { x -= w; c.setBounds (x, by, w, bh); x -= dim::btnGap; };
    put (zoom, 56); x -= 6; put (helpBtn, 60); put (langBtn, 44); x -= 10; put (tourBtn, 70); x -= 10; put (autoBtn, 64); put (trackBtn, 70); put (demoBtn, 70);

    // ANSWER
    auto a = answerArea.reduced (16, 14); int y = a.getY() + 20 + 18;
    const int bw = (a.getWidth() - 5 * dim::btnGap) / 6;
    for (int i = 0; i < 12; ++i) tonicBtn[i].setBounds (a.getX() + (i % 6) * (bw + dim::btnGap), y + (i / 6) * (dim::btnH + dim::btnGap), bw, dim::btnH);
    y += 2 * dim::btnH + dim::btnGap + 10 + 18;
    const int hw = (a.getWidth() - dim::btnGap) / 2;
    majBtn.setBounds (a.getX(), y, hw, dim::btnH); minBtn.setBounds (a.getX() + hw + dim::btnGap, y, hw, dim::btnH);
    y += dim::btnH + 10;
    checkBtn.setBounds (a.getX(), y, hw, dim::btnH); revealBtn.setBounds (a.getX() + hw + dim::btnGap, y, hw, dim::btnH);
    y += dim::btnH + 10;
    const int by2 = a.getBottom() - dim::hotBox;
    resultR = { a.getX(), y, a.getWidth(), by2 - 10 - y };
    playBtn.setBounds (a.getX(), by2, dim::hotBox, dim::hotBox);
    const int rw = a.getWidth() - dim::hotBox - 8;
    newBtn.setBounds (a.getX() + dim::hotBox + 8, by2, rw, 25); droneBtn.setBounds (a.getX() + dim::hotBox + 8, by2 + 27, rw, 25);

    // ROLL
    auto r = rollArea.reduced (16, 14);
    rollGrid = { r.getX() + 30, r.getY() + 34, r.getWidth() - 30 - 130, 12 * 19 };
    barsR = { rollGrid.getRight() + 16, rollGrid.getY(), r.getRight() - rollGrid.getRight() - 16, rollGrid.getHeight() };
    estR = { r.getX(), rollGrid.getBottom() + 14, r.getWidth(), r.getBottom() - rollGrid.getBottom() - 14 };

    // HINT
    auto h = hintArea.reduced (16, 14); int hy = h.getY() + 26;
    for (int i = 0; i < 6; ++i) { stepRow[i] = { h.getX(), hy, h.getWidth(), 44 }; hy += 46; }
    const int hbw = (h.getWidth() - dim::btnGap) / 2;
    kbArea = { h.getX(), h.getBottom() - dim::btnH - 14 - 64, h.getWidth(), 64 };
    hintBtn.setBounds (h.getX(), h.getBottom() - dim::btnH, hbw, dim::btnH); autoHintBtn.setBounds (h.getX() + hbw + dim::btnGap, h.getBottom() - dim::btnH, hbw, dim::btnH);

    // EXPLAIN
    const int cw = (dockArea.getWidth() - 5 * 8) / 6;
    for (int i = 0; i < 6; ++i) cardR[i] = { dockArea.getX() + i * (cw + 8), dockArea.getY() + 28, cw, dockArea.getHeight() - 28 };
    help.setBounds (getLocalBounds());
}

int KeyFinderView::focusStep() const
{
    if (proc.player.tourActive() && proc.player.stage() >= 0) return proc.player.stage();
    if (manualFocus >= 0) return manualFocus;
    return proc.hints() > 0 ? proc.hints() - 1 : -1;
}
bool KeyFinderView::stepOpen (int i) const { return proc.player.tourActive() || i < proc.hints() || proc.isRevealed(); }

// mini keyboard: C4..C5 (13 keys), semitone 0..12. Black keys sit between the white ones.
juce::Rectangle<int> KeyFinderView::kbKeyRect (int semi) const
{
    static const int whiteIdx[13] { 0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6, 7 };
    const int ww = kbArea.getWidth() / 8; const int bw = ww * 6 / 10;
    if (whiteIdx[semi] >= 0) return { kbArea.getX() + whiteIdx[semi] * ww, kbArea.getY(), ww - 1, kbArea.getHeight() };
    const int left = whiteIdx[semi - 1];
    return { kbArea.getX() + (left + 1) * ww - bw / 2, kbArea.getY(), bw, kbArea.getHeight() * 6 / 10 };
}
int KeyFinderView::kbHit (juce::Point<int> p) const
{
    static const int blacks[5] { 1, 3, 6, 8, 10 };
    for (int b : blacks) if (kbKeyRect (b).contains (p)) return b;
    for (int s = 0; s <= 12; ++s) if ((s == 0 || s == 2 || s == 4 || s == 5 || s == 7 || s == 9 || s == 11 || s == 12) && kbKeyRect (s).contains (p)) return s;
    return -1;
}

void KeyFinderView::mouseDown (const juce::MouseEvent& e)
{
    { const int k = kbHit (e.getPosition()); if (k >= 0) { kbDown = k; proc.playKey (60 + k); repaint(); return; } }
    for (int i = 0; i < 6; ++i)
        if ((stepRow[i].contains (e.getPosition()) || cardR[i].contains (e.getPosition()))) { if (! proc.player.tourActive() && i >= proc.hints()) { proc.setHints (i + 1); manualFocus = -1; } else manualFocus = (manualFocus == i ? -1 : i); repaint(); return; }   // a click on a locked step opens the hints up to it
}

void KeyFinderView::refreshAnalysis()
{
    double mx = 0; for (int p = 0; p < 12; ++p) { hist[(size_t) p] = proc.analyzer.getChroma (p); mx = std::max (mx, hist[(size_t) p]); bassC[(size_t) p] = proc.analyzer.getBass (p); }
    sounding = proc.analyzer.frameCount() >= 4 && mx > 0;
    usedMask = 0; for (int p = 0; p < 12; ++p) if (mx > 0 && hist[(size_t) p] >= 0.2 * mx) usedMask |= 1u << p;
    lastPc = proc.analyzer.getLastPc();
    bassPc = -1; float bm = 0.0f; for (int p = 0; p < 12; ++p) if (bassC[(size_t) p] > bm) { bm = bassC[(size_t) p]; bassPc = p; }
    // the "last note" stand-in: DEMO = the last sounding note; TRACK = the bass note
    const int endPc = proc.trackSource() ? (bm > 0.99f ? bassPc : -1) : lastPc;
    rank = sounding ? csn::rankKeys (hist, usedMask, -1, endPc) : std::vector<csn::KeyScore>();
}

void KeyFinderView::timerCallback()
{
    refreshAnalysis();
    // AUTO HINT: one more hint per loop of the melody (TRACK: every 12 s while sound is coming in)
    if (proc.autoHint() && ! proc.isChecked() && ! proc.player.tourActive())
    {
        if (! proc.trackSource()) { const int l = proc.player.loops(); if (l > lastLoops) { proc.setHints (proc.hints() + 1); manualFocus = -1; } lastLoops = l; }
        else if (sounding) { hintClock += 1.0 / 30.0; if (hintClock > 12.0) { hintClock = 0.0; proc.setHints (proc.hints() + 1); } }
    }
    else lastLoops = proc.player.loops();
    syncButtons();
}

void KeyFinderView::doCheck()
{
    if (proc.ansTonic() < 0 || proc.ansMode() < 0) return;
    proc.setChecked (true); repaint();
}

juce::String KeyFinderView::stepValue (int i) const
{
    if (i == 0) return sounding ? juce::String (csn::pcName ([&] { int b = 0; for (int p = 1; p < 12; ++p) if (hist[(size_t) p] > hist[(size_t) b]) b = p; return b; }(), false)) : "-";
    if (i == 1) { if (proc.trackSource()) return bassPc >= 0 ? "BASS " + juce::String (csn::pcName (bassPc, false)) : juce::String ("-"); return lastPc >= 0 ? juce::String (csn::pcName (lastPc, false)) : juce::String ("-"); }
    const int tonic = proc.player.tourActive() ? 0 : proc.ansTonic();   // the tour is always in C
    if (i == 2) { if (tonic < 0) return tr ("トニックを選ぶ", "pick a tonic first"); return juce::String (csn::pcName (tonic, false)) + (proc.player.tourActive() || proc.apvts.getRawParameterValue (pid::drone)->load() > 0.5f ? "  ON" : tr ("  DRONE を押す", "  press DRONE")); }
    if (i == 3)
    {
        if (! sounding) return "-";
        juce::String s; int fit = 0;
        for (int p = 0; p < 12; ++p) if (usedMask & (1u << p)) s << csn::pcName (p, false) << " ";
        for (auto& k : rank) if (k.outside == 0) ++fit;
        return s.trim() + "  /  " + juce::String (fit) + tr (" キーが該当", " keys fit");
    }
    if (i == 4)
    {
        const int t = tonic; if (t < 0) return tr ("トニックを選ぶ", "pick a tonic first");
        const float M3 = (float) hist[(size_t) ((t + 4) % 12)], m3 = (float) hist[(size_t) ((t + 3) % 12)];
        return "M3 " + juce::String (juce::roundToInt (M3 * 100)) + "%  m3 " + juce::String (juce::roundToInt (m3 * 100)) + "%  " + (M3 > m3 * 1.5f ? "MAJOR" : m3 > M3 * 1.5f ? "MINOR" : "?");
    }
    if (! (proc.isChecked() || proc.player.tourActive()) ) return tr ("CHECK のあとに表示", "shown after CHECK");
    const int t = proc.ansTonic() >= 0 ? proc.ansTonic() : (rank.empty() ? 0 : rank[0].t); const bool mn = proc.ansMode() >= 0 ? proc.ansMode() == 1 : (rank.empty() ? false : rank[0].minor);
    const int relT = mn ? (t + 3) % 12 : (t + 9) % 12;
    return "REL " + juce::String (csn::pcName (relT, false)) + (mn ? "" : "m") + "  PAR " + csn::pcName (t, false) + (mn ? "" : "m") + "  5th " + csn::pcName ((t + 7) % 12, false) + (mn ? "m" : "");
}

int KeyFinderView::judge (int& at, int& am) const
{
    if (! proc.isChecked() && ! proc.isRevealed()) return -2;
    if (proc.trackSource()) { if (rank.empty()) return -2; at = rank[0].t; am = rank[0].minor ? 1 : 0; }
    else { const auto& s = csn::samples()[(size_t) juce::jlimit (0, 15, proc.qSample())]; at = (s.tonic + proc.qShift() + 120) % 12; am = s.minor ? 1 : 0; }
    const int t = proc.ansTonic(), md = proc.ansMode();
    if (t < 0 || md < 0) return -1;
    if (t == at && md == am) return 0;
    auto relMajor = [] (int tt, int mm) { return mm == 1 ? (tt + 3) % 12 : tt; };
    if (relMajor (t, md) == relMajor (at, am)) return 1;
    if (t == at) return 2;
    if ((t - at + 12) % 12 == 7 || (at - t + 12) % 12 == 7) return 3;
    return 4;
}

void KeyFinderView::rowHighlights (bool* hi, juce::Colour* hc, juce::String* tag, bool& dimOthers, bool& droneBand) const
{
    dimOthers = false; droneBand = false;
    const int foc = focusStep(); if (foc < 0 || ! stepOpen (foc) || ! sounding) return;
    const bool tour = proc.player.tourActive(); const int t = tour ? 0 : proc.ansTonic();
    auto mark = [&] (int pc, juce::Colour c, const juce::String& s) { pc = ((pc % 12) + 12) % 12; hi[pc] = true; hc[pc] = c; tag[pc] = s; };
    if (foc == 0) { int b = 0; for (int p = 1; p < 12; ++p) if (hist[(size_t) p] > hist[(size_t) b]) b = p; mark (b, col::target, "HOME"); }
    if (foc == 1) { const int e = proc.trackSource() ? bassPc : lastPc; if (e >= 0) mark (e, col::target, proc.trackSource() ? "BASS" : "LAST"); }
    if (foc == 2 && t >= 0) { mark (t, col::target, "DRONE"); droneBand = true; }
    if (foc == 3) { dimOthers = true; for (int p = 0; p < 12; ++p) if (usedMask & (1u << p)) mark (p, col::data, "IN"); }
    if (foc == 4 && t >= 0) { mark (t, col::text, "1"); mark (t + 4, col::target, "M3"); mark (t + 3, col::gr, "m3"); }
    if (foc == 5 && (proc.isChecked() || tour))
    {
        const int tt = t >= 0 ? t : (rank.empty() ? 0 : rank[0].t); const bool mn = tour ? false : (proc.ansMode() >= 0 ? proc.ansMode() == 1 : (! rank.empty() && rank[0].minor));
        mark (tt, col::text, mn ? "MINOR" : "MAJOR"); mark (mn ? tt + 3 : tt + 9, col::target, "REL"); mark (tt + 7, col::data, "5th");
    }
}

juce::String KeyFinderView::resultText() const
{
    const int t = proc.ansTonic(), md = proc.ansMode();
    if (! proc.isChecked() && ! proc.isRevealed())
        return proc.trackSource() ? tr ("DAW を再生してキーを予想し、TONIC と MODE を選んで CHECK。推定との一致を見ます。", "Play the DAW, guess the key, set TONIC and MODE and press CHECK. It is compared with the estimate.")
                                  : tr ("曲を聴いて TONIC と MODE を選び、CHECK。分からなければ HINT を開く。", "Listen, set TONIC and MODE, press CHECK. Open a HINT if you are stuck.");
    int at, am;
    if (proc.trackSource()) { if (rank.empty()) return tr ("まだ音がありません。", "No sound yet."); at = rank[0].t; am = rank[0].minor ? 1 : 0; }
    else { const auto& s = csn::samples()[(size_t) juce::jlimit (0, 15, proc.qSample())]; at = (s.tonic + proc.qShift() + 120) % 12; am = s.minor ? 1 : 0; }
    juce::String ans = keyText (at, am == 1);
    if (t < 0 || md < 0) return (proc.trackSource() ? tr ("推定: ", "ESTIMATE: ") : tr ("答え: ", "ANSWER: ")) + ans;
    auto relMajor = [] (int tt, int mm) { return mm == 1 ? (tt + 3) % 12 : tt; };
    juce::String c;
    if (t == at && md == am) c = tr ("一致しています。", "Match.");
    else if (relMajor (t, md) == relMajor (at, am)) c = tr ("平行調と取り違えています。構成音は同じです。どの音に落ち着くかを聴き直しましょう。", "Relative key: same notes. Listen again for where it comes to rest.");
    else if (t == at) c = tr ("同主調と取り違えています。トニックは合っています。第3音を聴き比べましょう。", "Parallel key: the tonic is right. Compare the 3rd.");
    else if ((t - at + 12) % 12 == 7 || (at - t + 12) % 12 == 7) c = tr ("属調または下属調です。違う1音が出てくるか確認しましょう。", "A fifth away: check whether the one different note appears.");
    else c = tr ("別のキーです。DRONE で長い音が溶けるキーを探しましょう。", "Another key. Use DRONE to find the key the long notes melt into.");
    return c;
}

// ---------------------------------------------------------------------------------------------------------------------------------
void KeyFinderView::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
    paintTop (g); paintAnswer (g); paintRoll (g); paintHint (g); paintDock (g);
}

void KeyFinderView::paintTop (juce::Graphics& g)
{
    drawTopBar (g, barArea);
    g.setColour (col::text); g.setFont (caps (13.0f, 0.12f)); g.drawText ("CSN010  KEY FINDER", barArea.withTrimmedLeft (16).withWidth (260), juce::Justification::centredLeft, false);
    g.setColour (col::sub); g.setFont (sans (11.0f).withExtraKerningFactor (0.04f)); g.drawText ("Composition Study Note", barArea.withTrimmedLeft (200).withWidth (200), juce::Justification::centredLeft, false);
    g.setColour (col::text); g.setFont (mono (12.0f, true)); g.drawText ("v" + juce::String (JucePlugin_VersionString), barArea.withTrimmedLeft (400).withWidth (80), juce::Justification::centredLeft, false);
    // TASK row
    auto t = taskArea;
    g.setColour (col::text); g.fillRect (juce::Rectangle<int> (t.getX(), t.getY() + 4, dim::chip, dim::chip));
    g.setColour (col::hotFg); g.setFont (caps (12.0f, 0.02f)); g.drawText ("1", juce::Rectangle<int> (t.getX(), t.getY() + 4, dim::chip, dim::chip), juce::Justification::centred, false);
    drawCaps (g, "TASK", t.withTrimmedLeft (dim::chip + 10).withWidth (50), col::sub);
    g.setColour (col::text); g.setFont (sans (15.0f, true));
    juce::String task;
    if (proc.player.tourActive()) task = tr ("TOUR：6つの判別方法を自動で見せています。見て聴くだけで大丈夫です。", "TOUR: the 6 methods are shown automatically. Just watch and listen.");
    else if (proc.trackSource()) task = tr ("DAW の音のキー（トニックと長調／短調）を当てよう。", "Find the key (tonic and major / minor) of the DAW audio.");
    else task = tr ("流れているメロディのキー（トニックと長調／短調）を当てよう。", "Find the key (tonic and major / minor) of the melody.");
    g.drawText (task, t.withTrimmedLeft (dim::chip + 64), juce::Justification::centredLeft, false);
    { int at = 0, am = 0; const int k = judge (at, am);
      if (k >= 0) { const juce::Colour vc = k == 0 ? col::data : (k <= 3 ? col::target : col::gr); const juce::String w = k == 0 ? "CORRECT" : k == 1 ? "RELATIVE KEY" : k == 2 ? "PARALLEL KEY" : k == 3 ? "FIFTH AWAY" : "NOT QUITE";
          auto chip = juce::Rectangle<int> (t.getRight() - (k == 0 ? 220 : 150), t.getY() + (k == 0 ? 0 : 4), k == 0 ? 220 : 150, k == 0 ? 30 : 22); g.setColour (k == 0 ? vc : vc.withAlpha (0.35f)); g.fillRect (chip); g.setColour (k == 0 ? col::hotFg : col::text); g.setFont (caps (13.0f, 0.08f)); g.drawText (w, chip, juce::Justification::centred, false); } }
}

void KeyFinderView::paintAnswer (juce::Graphics& g)
{
    drawPanel (g, answerArea);
    auto a = answerArea.reduced (16, 14);
    drawCaps (g, "ANSWER", a.withHeight (20), col::text, juce::Justification::centredLeft, 12.0f);
    drawCaps (g, "TONIC", { a.getX(), a.getY() + 20, a.getWidth(), 16 }, col::sub);
    drawCaps (g, "MODE", { a.getX(), majBtn.getY() - 18, a.getWidth(), 16 }, col::sub);
    // result card: verdict first (big word, colour = data match / amber near miss / red miss), then YOU vs KEY, then the comment
    auto r = resultR; g.setColour (col::raised); g.fillRect (r);
    int at = 0, am = 0; const int k = judge (at, am);
    juce::Colour vc = col::sub; juce::String word;
    if (k == 0) { vc = col::data; word = "CORRECT"; }
    else if (k >= 1 && k <= 3) { vc = col::target; word = k == 1 ? "RELATIVE KEY" : k == 2 ? "PARALLEL KEY" : "FIFTH AWAY"; }
    else if (k == 4) { vc = col::gr; word = "NOT QUITE"; }
    auto in = r.reduced (14, 8).withTrimmedLeft (4);
    if (k >= 0)
    {
        g.setColour (vc.withAlpha (k == 0 ? 1.0f : 0.08f)); g.fillRect (r); if (k != 0) { g.setColour (vc.withAlpha (0.7f)); g.fillRect (r.withWidth (4)); }
        if (k == 0)
        {   // CORRECT: the loudest thing on screen. Solid fill, big word.
            g.setColour (vc); g.fillRect (r); g.setColour (col::hotFg);
            g.setFont (caps (34.0f, 0.06f)); g.drawText (word, in.removeFromTop (44), juce::Justification::centredLeft, false);
            g.setFont (mono (16.0f, true));
            g.drawText ("YOU     " + keyText (proc.ansTonic(), proc.ansMode() == 1), in.removeFromTop (24), juce::Justification::centredLeft, false);
            g.drawText ((proc.trackSource() ? "ESTIMATE " : "KEY     ") + keyText (at, am == 1), in.removeFromTop (24), juce::Justification::centredLeft, false);
        }
        else
        {   // a miss: small and quiet; the right answer is a plain line
            g.setFont (caps (13.0f, 0.08f)); g.drawText (word, in.removeFromTop (20), juce::Justification::centredLeft, false);
            g.setFont (mono (12.0f)); g.setColour (col::sub);
            g.drawText ("YOU     " + keyText (proc.ansTonic(), proc.ansMode() == 1), in.removeFromTop (18), juce::Justification::centredLeft, false);
            g.setColour (col::text); g.drawText ((proc.trackSource() ? "ESTIMATE " : "KEY     ") + keyText (at, am == 1), in.removeFromTop (18), juce::Justification::centredLeft, false);
        }
        in.removeFromTop (6);
    }
    auto txt = resultText();
    if (k == -1) { g.setColour (col::text); g.setFont (mono (13.0f, true)); g.drawText ((proc.trackSource() ? "ESTIMATE " : "KEY     ") + keyText (at, am == 1), in.removeFromTop (22), juce::Justification::centredLeft, false); txt = {}; }
    if (proc.isChecked() && ! proc.trackSource() && proc.isRevealed()) txt += (txt.isEmpty() ? "" : "\n") + juce::String::fromUTF8 (csn::samples()[(size_t) juce::jlimit (0, 15, proc.qSample())].hint);
    drawLines (g, txt, in, sans (12.0f), k == 0 ? col::hotFg : col::text, 5, 1.45f);
}

void KeyFinderView::paintRoll (juce::Graphics& g)
{
    drawPanel (g, rollArea);
    auto r = rollArea.reduced (16, 14);
    drawCaps (g, "ROLL", r.withHeight (20), col::text, juce::Justification::centredLeft, 12.0f);
    drawCaps (g, tr ("ピッチクラス（約11秒）", "PITCH CLASSES (about 11 s)"), r.withTrimmedLeft (60).withHeight (20), col::sub);
    const int rowH = rollGrid.getHeight() / 12;
    const int F = csn::KeyAnalyzer::kFrames; const int head = proc.analyzer.rollHead();
    const float cw = (float) rollGrid.getWidth() / (float) F;
    bool hi[12] {}; juce::Colour hc[12]; juce::String tag[12]; bool dimOthers = false, droneBand = false;
    rowHighlights (hi, hc, tag, dimOthers, droneBand);
    { int at = 0, am = 0; const int k = judge (at, am);   // after a miss the right tonic row is marked on the ROLL
      if (k >= 1 && ! hi[at]) { hi[at] = true; hc[at] = col::data; tag[at] = "ANSWER"; } }
    static const bool black[12] { false, true, false, true, false, false, true, false, true, false, true, false };
    for (int row = 0; row < 12; ++row)
    {
        const int pc = 11 - row; const int y = rollGrid.getY() + row * rowH;
        g.setColour (black[pc] ? col::ring.darker (0.3f) : col::ring); g.fillRect (rollGrid.getX(), y, rollGrid.getWidth(), rowH - 1);
        const bool isAns = proc.ansTonic() == pc;
        if (hi[pc]) { g.setColour (hc[pc].withAlpha (0.14f)); g.fillRect (rollGrid.getX(), y, rollGrid.getWidth(), rowH - 1); }
        drawCaps (g, csn::pcName (pc, false), { r.getX(), y, 28, rowH }, hi[pc] ? hc[pc] : (isAns ? col::target : col::sub), juce::Justification::centredLeft, 10.0f);
        for (int f = 0; f < F; ++f)
        {
            const float v = proc.analyzer.getRoll ((head + f) % F, pc);
            if (v > 0.08f) { g.setColour ((hi[pc] ? hc[pc] : col::data).withAlpha (juce::jlimit (0.0f, 1.0f, v * v) * ((dimOthers && ! hi[pc]) ? 0.25f : 1.0f))); g.fillRect ((float) rollGrid.getX() + (float) f * cw, (float) y, cw + 0.6f, (float) rowH - 1.0f); }
        }
        if (isAns) { g.setColour (col::target); g.drawRect (rollGrid.getX(), y, rollGrid.getWidth(), rowH - 1, 1); }
        if (hi[pc]) { g.setColour (hc[pc]); g.drawRect (rollGrid.getX(), y, rollGrid.getWidth(), rowH - 1, 2);
                      g.setFont (caps (10.0f, 0.1f)); g.drawText (tag[pc], juce::Rectangle<int> (rollGrid.getRight() - 90, y, 84, rowH - 1), juce::Justification::centredRight, false); }
        if (droneBand && hi[pc]) { g.setColour (col::target.withAlpha (0.55f)); g.fillRect (rollGrid.getX(), y + rowH / 2 - 3, rollGrid.getWidth(), 6); }
    }
    // totals (the accumulated pitch classes, 10 s memory)
    drawCaps (g, tr ("合計", "TOTAL"), { barsR.getX(), r.getY() + 14, barsR.getWidth(), 18 }, col::sub);
    for (int row = 0; row < 12; ++row)
    {
        const int pc = 11 - row; const int y = barsR.getY() + row * rowH; const bool used = usedMask & (1u << pc);
        g.setColour (col::ring); g.fillRect (barsR.getX(), y, barsR.getWidth(), rowH - 1);
        g.setColour (hi[pc] ? hc[pc] : (used ? col::data : col::selected)); g.fillRect (barsR.getX(), y, (int) (barsR.getWidth() * hist[(size_t) pc]), rowH - 1);
    }
    // estimate
    auto e = estR;
    const bool hide = ! proc.trackSource() && ! proc.isChecked() && ! proc.player.tourActive();
    drawCaps (g, tr ("キー推定（相関＋終止音）", "KEY ESTIMATE (correlation + end note)"), e.withHeight (18), col::sub);
    e.removeFromTop (22);
    const int cwid = (e.getWidth() - 16) / 3;
    for (int i = 0; i < 3; ++i)
    {
        auto c = juce::Rectangle<int> (e.getX() + i * (cwid + 8), e.getY(), cwid, juce::jmin (74, e.getHeight()));
        const bool top = i == 0 && ! hide && ! rank.empty();   // the first candidate: solid fill, big type
        g.setColour (top ? col::data : col::raised); g.fillRect (c);
        g.setColour (hide ? col::sub : (top ? col::hotFg : col::text)); g.setFont (mono (i == 0 ? 24.0f : 14.0f, true));
        juce::String name = hide ? "???" : (rank.size() > (size_t) i ? keyText (rank[(size_t) i].t, rank[(size_t) i].minor) : juce::String ("-"));
        g.drawText (name, c.reduced (12, 6).withHeight (30), juce::Justification::centredLeft, false);
        if (! hide && rank.size() > (size_t) i)
        {
            const float sc = (float) juce::jlimit (0.0, 1.0, rank[(size_t) i].score);
            g.setColour (top ? col::hotFg.withAlpha (0.25f) : col::ring); g.fillRect (c.getX() + 12, c.getBottom() - 22, c.getWidth() - 24, 6);
            g.setColour (top ? col::hotFg : col::sub); g.fillRect (c.getX() + 12, c.getBottom() - 22, (int) ((c.getWidth() - 24) * sc), 6);
            g.setColour (top ? col::hotFg : col::sub); g.setFont (mono (11.0f)); g.drawText (juce::String (rank[(size_t) i].score, 2), c.reduced (12, 6).withHeight (18).withY (c.getY() + 32), juce::Justification::centredRight, false);
        }
    }
    if (focusStep() == 3 && stepOpen (3) && sounding)
    {   // step 4 (SCALE): every key that contains all the notes used, shown as chips (alphabetical order, so no ranking hint)
        std::vector<std::pair<int, bool>> fit; for (auto& k : rank) if (k.outside == 0) fit.push_back ({ k.t, k.minor });
        std::sort (fit.begin(), fit.end(), [] (auto& a, auto& b) { return a.second != b.second ? ! a.second : a.first < b.first; });
        const int y0 = e.getY() + 78; drawCaps (g, tr ("該当するキー", "KEYS THAT FIT") + "  " + juce::String ((int) fit.size()), { e.getX(), y0, e.getWidth(), 16 }, col::data);
        int x = e.getX(), y = y0 + 22; const int cwChip = 78, chH = 26;
        for (auto& f : fit)
        {
            if (x + cwChip > e.getRight()) { x = e.getX(); y += chH + 6; }
            const juce::Rectangle<int> c (x, y, cwChip, chH);
            g.setColour (col::data.withAlpha (0.18f)); g.fillRect (c); g.setColour (col::data); g.drawRect (c, 1);
            g.setColour (col::text); g.setFont (mono (13.0f, true));
            g.drawText (juce::String (csn::pcName (f.first, csn::prefersFlat (f.first, f.second))) + (f.second ? " minor" : " major"), c, juce::Justification::centred, false);
            x += cwChip + 6;
        }
    }
    else if (hide) drawLines (g, tr ("推定は CHECK のあとに表示されます。", "The estimate is shown after CHECK."), { e.getX(), e.getY() + 80, e.getWidth(), 20 }, sans (12.0f), col::sub, 1);
    else if (! sounding) drawLines (g, tr ("音が入ると推定が出ます。", "The estimate appears when sound comes in."), { e.getX(), e.getY() + 80, e.getWidth(), 20 }, sans (12.0f), col::sub, 1);
}

void KeyFinderView::paintHint (juce::Graphics& g)
{
    drawPanel (g, hintArea);
    auto h = hintArea.reduced (16, 14);
    drawCaps (g, "HINT", h.withHeight (20), col::text, juce::Justification::centredLeft, 12.0f);
    drawCaps (g, juce::String (proc.hints()) + " / 6", h.withHeight (20), col::sub, juce::Justification::centredRight);
    // mini keyboard
    drawCaps (g, tr ("ミニ鍵盤（押すと音が出ます）", "MINI KEYBOARD (click to play)"), { kbArea.getX(), kbArea.getY() - 18, kbArea.getWidth(), 16 }, col::sub);
    for (int pass = 0; pass < 2; ++pass)
        for (int s = 0; s <= 12; ++s)
        {
            const bool blk = s == 1 || s == 3 || s == 6 || s == 8 || s == 10; if (blk != (pass == 1)) continue;
            const auto r = kbKeyRect (s); const bool dn = kbDown == s;
            g.setColour (dn ? col::target : (blk ? col::bg : col::text)); g.fillRect (r);
            if (blk) { g.setColour (col::ring); g.drawRect (r, 1); }
            else if (s == 0 || s == 12) { g.setColour (col::hotFg.withAlpha (0.6f)); g.setFont (caps (9.0f, 0.04f)); g.drawText ("C", r.withTrimmedBottom (3), juce::Justification::centredBottom, false); }
        }
    const int foc = focusStep();
    for (int i = 0; i < 6; ++i)
    {
        auto r = stepRow[i]; const bool open = stepOpen (i), on = i == foc;
        g.setColour (on ? col::selected : col::raised); g.fillRect (r);
        auto chip = juce::Rectangle<int> (r.getX() + 10, r.getY() + 11, dim::chip, dim::chip);
        g.setColour (on ? col::text : col::selected); g.fillRect (chip);
        g.setColour (on ? col::hotFg : (open ? col::text : col::sub)); g.setFont (caps (12.0f, 0.02f)); g.drawText (juce::String (i + 1), chip, juce::Justification::centred, false);
        drawCaps (g, ja() ? juce::String::fromUTF8 (kStepJa[i]) : juce::String (kStepEn[i]), { chip.getRight() + 10, r.getY() + 4, r.getWidth() - 50, 18 }, open ? col::text : col::sub);
        g.setColour (open ? col::data : col::sub.withAlpha (0.55f)); g.setFont (mono (12.0f));
        g.drawText (open ? stepValue (i) : "LOCKED", juce::Rectangle<int> (chip.getRight() + 10, r.getY() + 22, r.getWidth() - 46, 18), juce::Justification::centredLeft, true);
        if (on) drawDot (g, (float) r.getRight() - 14.0f, (float) r.getY() + 14.0f, 7.0f, col::text);
    }
}

void KeyFinderView::paintIcon (juce::Graphics& g, int step, juce::Rectangle<int> r)
{
    const float x = (float) r.getX(), y = (float) r.getY(), w = (float) r.getWidth(), h = (float) r.getHeight();
    g.setColour (col::ring); g.fillRect (r);
    auto bar = [&] (float bx, float by, float bw, float bh, juce::Colour c) { g.setColour (c); g.fillRect (bx, by, bw, bh); };
    if (step == 0) for (int i = 0; i < 12; ++i) { const float v = i == 0 ? 0.95f : (i == 7 || i == 4 ? 0.55f : 0.2f); bar (x + 8 + i * (w - 16) / 12.0f, y + h - 6 - v * (h - 14), (w - 16) / 12.0f - 2, v * (h - 14), i == 0 ? col::target : col::data); }
    if (step == 1) { const float ys[] { .45f, .3f, .5f, .35f, .6f, .5f }; for (int i = 0; i < 6; ++i) bar (x + 8 + i * 20, y + 6 + ys[i] * (h - 22), 16, 6, col::data); bar (x + 8 + 6 * 20, y + h - 16, w - 20 - 6 * 20, 6, col::target); }
    if (step == 2) { bar (x + 8, y + h - 14, w - 16, 7, col::target.withAlpha (0.55f)); const float ys[] { .2f, .4f, .3f, .5f, .25f, .45f, .35f }; for (int i = 0; i < 7; ++i) bar (x + 8 + i * (w - 16) / 7.0f, y + 6 + ys[i] * (h - 26), (w - 16) / 7.0f - 3, 6, col::data); }
    if (step == 3) for (int i = 0; i < 12; ++i) { static const bool in[12] { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 }; bar (x + 8 + i * (w - 16) / 12.0f, y + 8, (w - 16) / 12.0f - 2, h - 16, in[i] ? col::data : col::selected); }
    if (step == 4) { for (int k = 0; k < 2; ++k) { const float by = y + 8 + (float) k * (h - 16) / 2.0f; const int semis = k == 0 ? 4 : 3; bar (x + 8, by + 3, 8, 6, col::data); bar (x + 8 + semis * 10 + 14, by + 3, 8, 6, col::data); bar (x + 8, by + 10, semis * 10 + 22, 2, col::target); g.setColour (col::sub); g.setFont (mono (10.0f)); g.drawText (k == 0 ? "M3 = 4" : "m3 = 3", juce::Rectangle<float> (x + 100, by, 70, 14).toNearestInt(), juce::Justification::centredLeft, false); } }
    if (step == 5) { g.setColour (col::data); g.fillEllipse (x + 20, y + 10, 26, 26); g.setColour (col::target); g.fillEllipse (x + w - 46, y + 10, 26, 26); g.setColour (col::sub); g.drawLine (x + 46, y + 23, x + w - 46, y + 23, 1.5f); g.setColour (col::hotFg); g.setFont (mono (11.0f, true)); g.drawText ("C", juce::Rectangle<float> (x + 20, y + 10, 26, 26).toNearestInt(), juce::Justification::centred, false); g.drawText ("Am", juce::Rectangle<float> (x + w - 46, y + 10, 26, 26).toNearestInt(), juce::Justification::centred, false); }
}

void KeyFinderView::paintDock (juce::Graphics& g)
{
    drawPanel (g, dockArea);
    drawCaps (g, "EXPLAIN", dockArea.withTrimmedLeft (16).withHeight (28), col::text, juce::Justification::centredLeft, 12.0f);
    drawCaps (g, tr ("見て聴くだけで分かる6つの判別方法。TOUR で自動再生。", "6 ways to find the key. Press TOUR to play them automatically."), dockArea.withTrimmedLeft (110).withHeight (28), col::sub);
    const int foc = focusStep();
    for (int i = 0; i < 6; ++i)
    {
        auto c = cardR[i]; const bool on = i == foc;
        g.setColour (on ? col::selected : col::raised); g.fillRect (c.withTrimmedTop (0).withTrimmedBottom (4));
        auto in = c.reduced (10, 8);
        auto chip = juce::Rectangle<int> (in.getX(), in.getY(), dim::chip, dim::chip);
        g.setColour (on ? col::text : col::selected); g.fillRect (chip);
        g.setColour (on ? col::hotFg : col::text); g.setFont (caps (12.0f, 0.02f)); g.drawText (juce::String (i + 1), chip, juce::Justification::centred, false);
        drawCaps (g, ja() ? juce::String::fromUTF8 (kStepJa[i]) : juce::String (kStepEn[i]), { chip.getRight() + 8, in.getY(), in.getWidth() - 40, dim::chip }, col::text);
        if (on) drawDot (g, (float) c.getRight() - 14.0f, (float) in.getY() + 11.0f, 7.0f, col::text);
        drawLines (g, ja() ? juce::String::fromUTF8 (kBodyJa[i]) : juce::String (kBodyEn[i]), { in.getX(), in.getY() + 30, in.getWidth(), 76 }, sans (11.0f), col::sub, 6, 1.38f);
        paintIcon (g, i, { in.getX(), c.getBottom() - 4 - 8 - 44, in.getWidth(), 44 });
    }
}
