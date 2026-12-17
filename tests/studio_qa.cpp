// SPDX-License-Identifier: GPL-3.0-only
// Developer-only harness. This is a distinct, piano-specific test entry point.
// Uses Ayaori Studio's real catalog, trust dialog, note editor, preview and transport.
#include "ay_smoke.cpp"
#include <QLoggingCategory>
Q_LOGGING_CATEGORY(launchLog,"ayaori.startup",QtWarningMsg)
namespace ui {
int adagioTest(QStringList args) {
    verify(args.size()==5);
    const auto pkg=native::inspect(args[1],"org.ayaori.adagio",args[2]);
    verify(pkg.editorPin==args[3] && !pkg.editor.isEmpty());
    auto installed=pkg;QDir out(args[4]);verify(QDir().mkpath(out.path()));
    QTemporaryDir tmp(out.absoluteFilePath("adagio-XXXXXX"));verify(tmp.isValid());
    QDir root(tmp.path());installed.path=root.filePath("Devices/Adagio.ayplug");
    stage(pkg,installed.path,true);
    auto session=std::make_unique<Window>(true,root.filePath("options.json"),root.path());
    auto& w=*session;w.resize(1440,900);w.show();w.activateWindow();pump();
    auto prefs=w.prefs;prefs.folders.add(Source::Plugins,root.filePath("Devices"));w.applyPreferences(prefs);
    waitFor([&]{return !w.library->scanning();});
    pick(w,installed,out);allow(installed,true,false);ready(w);
    auto* panel=QApplication::activeWindow();verify(panel && panel!=&w && panel->windowTitle()=="Adagio");
    panel->resize(1040,646);pump();
    verify(panel->grab().save(out.filePath("studio-editor.png")));
    std::puts("Studio picker -> explicit trust -> custom Adagio native window OK");
    auto patch=w.song.tracks[0].ay;
    sendMouse(panel,{79,476},QEvent::MouseButtonPress);
    sendMouse(panel,{79,440},QEvent::MouseMove);
    sendMouse(panel,{79,440},QEvent::MouseButtonRelease);ready(w);
    verify(w.song.tracks[0].ay!=patch);
    auto changed=w.song.tracks[0].ay;
    w.undo(false);ready(w);verify(w.song.tracks[0].ay==patch);
    w.undo(true);ready(w);verify(w.song.tracks[0].ay==changed);
    std::puts("Studio: Tone drag, Undo and Redo OK");
    sendMouse(panel,{465,629},QEvent::MouseButtonPress);
    waitFor([&]{return w.sound.previewing();});
    std::array<float,8192> monitor{};w.sound.pull(monitor.data(),4096);
    verify(std::any_of(monitor.begin(),monitor.end(),[](float v){return std::abs(v)>.00001f;}));
    sendMouse(panel,{465,629},QEvent::MouseButtonRelease);
    waitFor([&]{return !w.sound.previewing();});
    panel->close();pump();verify(!panel->isVisible());
    w.ay->open(0);pump();verify(QApplication::activeWindow()==panel);
    std::puts("Studio: key press, non-zero host PCM, release and reopen OK");
    panel->close();pump();
    w.changeView(View::Piano);pump();auto& r=*w.roll;
    r.changeTool(Roll::Draw);r.bases[0]=58;w.sync();pump();
    tap(&r,r.noteRect({0,0,Step,60,0}).center());verify(w.clip().notes.size()==1&&w.clip().notes[0].pitch==60);
    w.stop();ready(w);
    w.edit([&]{w.clip().notes.front().length=4*PPQ;w.song.cycle={PPQ,3*PPQ};});
    w.changeView(View::Arrange);ready(w);
    auto baseline=play(w,Rate);
    auto peak=*std::max_element(baseline.begin(),baseline.end());verify(peak>.001);
    w.sound.loop(false);w.sound.seek(0);w.sound.start();
    std::array<float,512> audio{};
    for(int i=0;i<80;i++){w.sound.pull(audio.data(),256);if(i%10==0)pump();}
    std::array<uint8_t,256> meters{};verify(w.ay->meters(0,meters.data(),meters.size())==88 && meters[60-21]);
    w.ay->open(0);pump();
    QThread::msleep(100);pump();verify(panel->grab().save(out.filePath("playing.png")));
    w.stop();panel->close();pump();
    std::printf("Studio: C4 from Piano Roll, peak %.6f, meter on key 60 OK\n",peak);
    auto path=root.filePath("quiet.ayaori");verify(w.saveAs(path));
    auto original=std::make_unique<Song>(w.song);
    w.openFile(path);ready(w);verify(w.song==*original && play(w,Rate)==baseline);
    auto printer=w.ay->printer();
    for(const int rate:{44100,48000}){
        ExportSpec options;options.rate=rate;options.encoding=Encoding::Pcm16;options.end=2*PPQ;
        auto wav=pathOf(out.filePath("adagio-"+QString::number(rate)+".wav"));
        auto audio=printer.run(w.song,options,nullptr);
        exportSong(w.song,wav,options,nullptr,{},{},audio);
        const auto pcm=readWav(wav);verify(pcm->frames()==rate);
        if(rate==Rate){
            double error=0;
            for(size_t i=0;i<baseline.size();++i)
                error=std::max(error,std::abs(std::clamp(double(baseline[i]),-1.,1.)-pcm->pcm[i]/32768.));
            verify(error<0.0001);
            std::printf("Studio: WAV peak drift %.9f\n",error);
        }
    }
    std::puts("Studio: save, reopen, exact PCM and both WAV exports OK");
    return 0;
}
}
int main(int argc,char** argv)try {
    QApplication app(argc,argv);app.setQuitOnLastWindowClosed(false);
    app.setOrganizationName("Ayaori");app.setApplicationName("Ayaori Studio");
    ui::style();return ui::adagioTest(app.arguments());
}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
