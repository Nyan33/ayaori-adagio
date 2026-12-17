// SPDX-License-Identifier: AGPL-3.0-only
// Advancing a parameter is one host transaction, not one Undo step per pixel.
#include "parameters.h"
#include "ayeditor.h"
#include "ay_editor_export.h"
#include <QApplication>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QPainter>
#include <QScreen>
#include <QThread>
#include <QTimer>
#include <QWidget>
#include <algorithm>
#include <cmath>
#include <array>

namespace adagio {
namespace {
constexpr int W=1040,H=646;
constexpr double keyTop=558, keyWidth=19.5, keyMargin=13;
constexpr double dialX(int i){return 79.+126.*i;}
constexpr double y=476;
const QColor light(242,222,193),rose(244,126,104);
bool black(int note) {
    switch(note%12) {case 1:case 3:case 6:case 8:case 10:return true;}
    return false;
}
QRectF keyRect(int midi) {
    int white=0;
    for(int i=21;i<midi;++i)white+=!black(i);
    const double x=keyMargin+white*keyWidth;
    if(black(midi))return {x-5.8,keyTop,11.6,49.5};
    return {x+.45,keyTop,keyWidth-.9,77.};
}
int noteAt(QPointF p) {
    for(bool raised:{true,false})for(int i=21;i<=108;++i)
        if(black(i)==raised && keyRect(i).contains(p))return i;
    return -1;
}
int controlAt(QPointF p) {
    for(int i=0;i<Count;++i)
        if(std::abs(p.x()-dialX(i))<53 && p.y()>419 && p.y()<548)return i;
    return -1;
}
void label(QPainter& p,QRectF rect,QString text,int size,QColor ink,
           double tracking=0,QFont::Weight weight=QFont::Medium) {
    QFont f("sans-serif");f.setStyleHint(QFont::SansSerif);
    f.setPixelSize(size);f.setWeight(weight);f.setLetterSpacing(QFont::AbsoluteSpacing,tracking);
    p.setPen(ink);p.setFont(f);p.drawText(rect,Qt::AlignCenter,text);
}
void scene(QPainter& p,const QPixmap& art) {
    p.drawPixmap(QRectF(0,0,W,410),art,art.rect());
    QLinearGradient dusk(0,0,490,0);
    dusk.setColorAt(0,QColor(11,14,24,239));dusk.setColorAt(.46,QColor(16,19,30,176));dusk.setColorAt(1,QColor(17,17,28,0));
    p.fillRect(0,0,490,410,dusk);
    QLinearGradient floor(0,316,0,410);
    floor.setColorAt(0,QColor(15,13,22,0));floor.setColorAt(1,QColor(12,13,20,161));p.fillRect(0,316,W,94,floor);
    p.save();
    p.translate(180,130);
    p.setPen(QPen(QColor(241,156,132),1.25));p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(-5,0),10.75,10.75);p.drawEllipse(QPointF(5,0),10.75,10.75);
    p.drawLine(-55,0,-23,0);p.drawLine(23,0,55,0);
    p.restore();
    QFont title;title.setFamilies({"Baskerville","Palatino Linotype","Liberation Serif","Times New Roman","DejaVu Serif"});
    title.setStyleHint(QFont::Serif);title.setItalic(true);title.setPixelSize(83);
    p.setFont(title);p.setPen(QColor(255,244,226));
    p.drawText(QRectF(10,142,340,112),Qt::AlignCenter,"Adagio");
    label(p,{13,261,340,19},"FELT PIANO",12,QColor(249,194,163),4.6,QFont::DemiBold);
}
void dial(QPainter& p,int i,float value,bool active,bool numeric) {
    p.save();p.translate(dialX(i),y);
    auto point=[](double t,double r) {double a=(135.+270.*t)*.017453292519943;return QPointF(r*std::cos(a),r*std::sin(a));};
    p.setPen(Qt::NoPen);
    QRadialGradient shadow(0,5,45);
    shadow.setColorAt(.5,QColor(0,0,0,235));shadow.setColorAt(.74,QColor(0,0,0,158));
    shadow.setColorAt(1,QColor(0,0,0,0));p.setBrush(shadow);p.drawEllipse(QPointF(0,5),45,45);
    // Graduations inset into a recessed annulus.
    for(int tick=0;tick<=24;++tick){
        double t=double(tick)/24;
        p.setPen(QPen(t<=value?QColor(233,153,124):QColor(112,114,127),tick%6?1:1.55));
        p.drawLine(point(t,40.5),point(t,tick%6?42.9:46));
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(5,6,9),3.7,Qt::SolidLine,Qt::RoundCap));
    p.drawArc(QRectF(-36,-36,72,72),-135*16,-270*16);
    p.setPen(QPen(active?light:rose,2.1,Qt::SolidLine,Qt::RoundCap));
    p.drawArc(QRectF(-36,-36,72,72),-135*16,-int(270*16*value));
    p.setPen(Qt::NoPen);
    QLinearGradient rim(0,-32,0,32);rim.setColorAt(0,QColor("#161620"));rim.setColorAt(.59,QColor("#090a11"));rim.setColorAt(1,QColor("#585966"));
    p.setBrush(rim);p.drawEllipse(QPointF(0,0),32,32);
    QConicalGradient metal(0,-1,42);
    static const char* stops[]={"#76707a","#ffead0","#918792","#635a60","#e1cfb8","#565460","#201f2a","#6f6870","#f3dfc5","#76707a"};
    for(int j=0;j<10;j++)metal.setColorAt(j/9.,QColor(stops[j]));
    p.setBrush(metal);p.drawEllipse(QPointF(0,-1),29.5,29.5);
    for(int j=0;j<72;++j) {
        double t=(j*5.-135.)/270.;
        p.setPen(QPen(QColor(15,15,24,114),.8));p.drawLine(point(t,26.8)-QPointF(0,1),point(t,29.4)-QPointF(0,1));
    }
    QLinearGradient bevel(0,-28,0,28);bevel.setColorAt(0,QColor("#9a979a"));bevel.setColorAt(.15,QColor("#514f5b"));
    bevel.setColorAt(.81,QColor("#171720"));bevel.setColorAt(1,QColor("#090910"));
    p.setPen(Qt::NoPen);p.setBrush(bevel);p.drawEllipse(QPointF(0,-2),27.75,27.75);
    QRadialGradient top(-7,-23,47);top.setColorAt(0,QColor(active?"#77737a":"#63616b"));top.setColorAt(.65,QColor("#353641"));top.setColorAt(1,QColor("#25232e"));
    p.setBrush(top);p.drawEllipse(QPointF(0,-2.5),25.7,25.7);
    p.setPen(QPen(QColor(255,240,215,16),.6));
    for(double r=8;r<25;r+=2.1)p.drawEllipse(QPointF(0,-2.5),r,r);
    auto a=point(value,12.)-QPointF(0,2.5),b=point(value,24.5)-QPointF(0,2.5);
    p.setPen(QPen(QColor(0,0,0,156),4.5,Qt::SolidLine,Qt::RoundCap));p.drawLine(a,b);
    p.setPen(QPen(light,2.45,Qt::SolidLine,Qt::RoundCap));p.drawLine(a,b);
    QString text=numeric?QString::number(qRound(value*100))+"%":QString::fromUtf8(knobs[i].name).toUpper();
    label(p,{-58,41,116,22},text,12,active?rose:light,1.37,QFont::DemiBold);
    p.restore();
}
using Pressed=std::array<uint8_t,88>;
void keyboard(QPainter& p,int sounding,const Pressed& held) {
    p.fillRect(QRectF(keyMargin-2,keyTop-4,1018,86),QColor("#0c0b10"));
    p.fillRect(QRectF(keyMargin,keyTop-3,1014,3),QColor("#9e3735"));
    for(bool raised:{false,true})for(int n=21;n<=108;++n) {
        if(black(n)!=raised)continue;
        auto rect=keyRect(n);bool pressed=sounding==n||held[n-21];
        QLinearGradient g(0,rect.top(),0,rect.bottom());
        p.setPen(Qt::NoPen);
        if(raised) {
            g.setColorAt(0,QColor("#0a0a13"));g.setColorAt(.88,QColor("#292931"));
            g.setColorAt(.90,QColor("#5c5b61"));g.setColorAt(.925,QColor("#21212b"));g.setColorAt(1,QColor("#0c0b14"));
            p.setBrush(QColor(0,0,8,90));p.drawRoundedRect(rect.adjusted(-.65,0,1.9,3),1,2);
        } else {
            g.setColorAt(0,QColor("#a69d93"));g.setColorAt(.22,QColor("#d6cec6"));
            g.setColorAt(.886,QColor("#fcf4e3"));g.setColorAt(.915,QColor("#ebe3d5"));g.setColorAt(.934,QColor("#b2a69f"));g.setColorAt(1,QColor("#8b837e"));
        }
        p.setBrush(g);p.drawRoundedRect(rect,1.4,1.5);
        if(pressed)p.fillRect(rect,QColor(247,112,84,180));
        if(n==60) label(p,rect.adjusted(0,49,0,-5),"C4",9,QColor("#554949"));
    }
}
struct Panel final: QWidget {
    AyEditorHostV1 host{};
    QPixmap art{":/adagio/assets/hall.png"};
    float values[Count]{},base{},dragValue{};
    bool available[Count]{};
    int dragged=-1,hover=-1,focus=-1,note=-1;
    QPointF origin,previous;
    uint32_t noteId{};
    bool pressing=false;
    Pressed held{};

    explicit Panel(const AyEditorHostV1& source):host(source) {
        host.asset=nullptr;host.assetBytes=0;
        setWindowTitle("Adagio");setAccessibleName("Adagio felt piano");
        setAttribute(Qt::WA_DeleteOnClose,false);
        setFocusPolicy(Qt::StrongFocus);setMouseTracking(true);
        setMinimumSize(520,323);
        auto bounds=screen()->availableGeometry().size()-QSize(24,62);
        resize(QSize(W,H).boundedTo(QSize(W,H).scaled(bounds,Qt::KeepAspectRatio)));
        auto* timer=new QTimer(this);
        connect(timer,&QTimer::timeout,this,[this]{if(isVisible())refresh();});
        timer->start(40);
    }
    ~Panel() override {stop();finish(false);}
    double scale()const{return std::min(width()/double(W),height()/double(H));}
    QPointF offset() const {return {(width()-scale()*W)/2,(height()-scale()*H)/2};}
    QPointF point(QPointF p)const{return (p-offset())/scale();}
    void refresh() {
        bool changed=false;
        for(int i=0;i<Count;++i){
            if(dragged==i)continue;
            float v=0;
            bool ok=host.read(host.context,knobs[i].id,&v)==1 && std::isfinite(v) && v>=0 && v<=1;
            if(!ok)v=knobs[i].initial;
            changed|=v!=values[i] || ok!=available[i];
            available[i]=ok;values[i]=v;
        }
        Pressed current{};
        if(host.meters(host.context,current.data(),current.size())!=current.size())current={};
        if(held!=current){held=current;changed=true;}
        if(changed)update();
    }
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.fillRect(rect(),QColor("#10101a"));
        p.translate(offset());p.scale(scale(),scale());
        p.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform|QPainter::TextAntialiasing);
        scene(p,art);
        QLinearGradient rail(0,410,0,H);
        rail.setColorAt(0,QColor("#50464d"));rail.setColorAt(.009,QColor("#292931"));
        rail.setColorAt(.022,QColor("#161620"));rail.setColorAt(.048,QColor("#30303b"));
        rail.setColorAt(.26,QColor("#252630"));rail.setColorAt(.6,QColor("#17171f"));rail.setColorAt(1,QColor("#10111a"));
        p.fillRect(0,410,W,H-410,rail);
        for(int i:{3,4,6,7}){
            p.fillRect(QRectF(dialX(i)-64.,438,1.,86),QColor(0,0,0,112));
            p.fillRect(QRectF(dialX(i)-63.,438,1.,86),QColor(255,235,215,19));
        }
        for(int i=0;i<Count;++i){
            if(!available[i])p.setOpacity(.38);
            dial(p,i,values[i],i==dragged||i==focus||i==hover,i==dragged||i==hover);
            p.setOpacity(1);
        }
        keyboard(p,note,held);
    }
    bool start(int i) {
        if(i<0||i>=Count||dragged>=0)return false;
        refresh();
        if(!available[i]||host.edit(host.context,AY_EDIT_BEGIN,knobs[i].id,values[i])!=1)return false;
        base=dragValue=values[i];dragged=i;focus=i;update();return true;
    }
    void finish(bool commit) {
        if(dragged<0)return;
        auto id=knobs[dragged].id;
        if(!commit || values[dragged]==base || host.edit(host.context,AY_EDIT_END,id,values[dragged])!=1)
            host.edit(host.context,AY_EDIT_CANCEL,id,base);
        dragged=-1;refresh();update();
    }
    void adjust(float v) {
        v=std::clamp(v,0.f,1.f);
        if(dragged<0 || v==values[dragged])return;
        if(host.edit(host.context,AY_EDIT_SET,knobs[dragged].id,v)!=1){finish(false);return;}
        values[dragged]=v;update();
    }
    void stop(){
        pressing=false;
        if(note>=0){host.preview(host.context,noteId,unsigned(note),0);note=-1;update();}
    }
    void play(QPointF pos){
        const int next=noteAt(pos);
        if(next==note)return;
        stop();pressing=true;
        if(next<0)return;
        if(++noteId==0)++noteId;
        float velocity=std::clamp(float(.13+.87*(pos.y()-keyTop)/keyRect(next).height()),.12f,1.f);
        if(host.preview(host.context,noteId,unsigned(next),velocity)==1)note=next;
        update();
    }
    void mousePressEvent(QMouseEvent* e)override{
        if(e->button()!=Qt::LeftButton)return;
        origin=previous=point(e->position());
        if(noteAt(origin)>=0){play(origin);return;}
        start(controlAt(origin));
    }
    void mouseDoubleClickEvent(QMouseEvent* e)override{
        if(e->button()!=Qt::LeftButton)return;
        int i=controlAt(point(e->position()));
        if(start(i)){adjust(knobs[i].initial);finish(true);}
        else if(i<0)mousePressEvent(e);
    }
    void mouseMoveEvent(QMouseEvent* e)override {
        auto pos=point(e->position());
        if(dragged>=0){
            const auto delta=pos-previous;previous=pos;
            dragValue=std::clamp(dragValue+float((delta.x()-delta.y())/((e->modifiers()&Qt::ShiftModifier)?900.:145.)),0.f,1.f);
            adjust(dragValue);
        } else if(pressing)play(pos);
        else {
            auto i=controlAt(pos);
            setCursor((i>=0 || noteAt(pos)>=0)?Qt::PointingHandCursor:Qt::ArrowCursor);
            if(i!=hover){hover=i;update();}
        }
    }
    void mouseReleaseEvent(QMouseEvent* e) override{
        if(e->button()!=Qt::LeftButton)return;
        if(dragged==Sustain && (origin-point(e->position())).manhattanLength()<3)adjust(base>=.62f?0.f:1.f);
        stop();finish(true);
    }
    void wheelEvent(QWheelEvent* e)override{
        if(!e->angleDelta().y() || !start(controlAt(point(e->position())))){e->ignore();return;}
        adjust(base+e->angleDelta().y()/((e->modifiers()&Qt::ShiftModifier)?120000.f:4000.f));finish(true);e->accept();
    }
    void keyPressEvent(QKeyEvent* e)override {
        if(e->key()==Qt::Key_Escape){stop();finish(false);focus=-1;update();return;}
        if(focus<0)focus=0;
        switch(e->key()){
            case Qt::Key_Right:case Qt::Key_Left:case Qt::Key_Up:case Qt::Key_Down:
                if(start(focus)){
                    int dir=(e->key()==Qt::Key_Right||e->key()==Qt::Key_Up)?1:-1;
                    adjust(base+dir*((e->modifiers()&Qt::ShiftModifier)?.001f:.01f));finish(true);
                }break;
            case Qt::Key_Home:if(start(focus)){adjust(knobs[focus].initial);finish(true);}break;
            case Qt::Key_Space:if(!e->isAutoRepeat()&&start(Sustain)){adjust(base<.62f?1.f:0.f);finish(true);}break;
            default:QWidget::keyPressEvent(e);return;
        }
    }
    bool focusNextPrevChild(bool next)override{
        focus=focus<0?(next?0:Count-1):(focus+(next?1:Count-1))%Count;update();return true;
    }
    void leaveEvent(QEvent*)override{hover=-1;update();}
    void hideEvent(QHideEvent*)override{stop();finish(false);hover=focus=-1;}
    void focusOutEvent(QFocusEvent*)override{stop();finish(false);focus=-1;update();}
};
void* create(const AyEditorHostV1* host)try {
    auto* app=qobject_cast<QApplication*>(QCoreApplication::instance());
    if(!app || QThread::currentThread()!=app->thread() || !host ||
       host->size<sizeof(*host) || host->abi!=AY_EDITOR_ABI_V1 || host->reserved ||
       !host->read || !host->edit || !host->preview || !host->meters ||
       (host->assetBytes && !host->asset))return nullptr;
    auto* p=new Panel(*host);
    if(p->art.isNull()){delete p;return nullptr;}
    return p;
} catch(...) {return nullptr;}
int32_t show(void* raw)try {
    if(!raw)return 0;
    auto& p=*static_cast<Panel*>(raw);
    p.refresh();p.showNormal();p.raise();p.activateWindow();return p.isVisible();
} catch(...){return 0;}
int32_t visible(const void* raw){return raw && static_cast<const Panel*>(raw)->isVisible();}
void hide(void* raw){if(raw)static_cast<Panel*>(raw)->hide();}
void destroy(void* raw){delete static_cast<Panel*>(raw);}
} // namespace
} // namespace adagio
extern "C" AY_EDITOR_EXPORT const AyEditorV1* ayaori_editor_v1(uint32_t abi) {
    static const AyEditorV1 editor{
        AY_EDITOR_ABI_V1,sizeof(AyEditorV1),88,0,"org.ayaori.adagio",
        adagio::create,adagio::show,adagio::visible,adagio::hide,adagio::destroy
    };
    return abi==AY_EDITOR_ABI_V1?&editor:nullptr;
}
