#include "scene.h"

class View : public QOpenGLWidget {
public:
    Scene s; int sel=-1, mode=0; // 0 órbita, 1 mover, 2 girar, 3 escalar
    std::function<void()> changed;
    QMatrix4x4 camera(QSize size) const {
        const Params &p=s.p; QMatrix4x4 vp;
        vp.perspective(p[3],float(size.width())/qMax(1,size.height()),.05f,2000);
        vp.translate(0,0,-p[2]); vp.rotate(p[1],1,0,0); vp.rotate(-p[0],0,1,0); vp.translate(-p[4],-p[5],-p[6]);
        return vp;
    }
    void pick(QPointF at) {
        int hit=-1; float best=1e9f;
        QMatrix4x4 vp=camera(size());
        for (int i=0;i<s.objs.size();i++) {
            const Obj &o=s.objs[i]; QMatrix4x4 m=vp*o.matrix();
            for (int t=0;t+24<=o.v.size();t+=24) {
                QPointF q[3]; float z=0; bool front=true;
                for (int k=0;k<3;k++) {
                    const float *v=o.v.constData()+t+k*8;
                    QVector4D c=m*QVector4D(v[0],v[1],v[2],1);
                    if (c.w()<=0) { front=false; break; }
                    q[k]={(c.x()/c.w()+1)*width()/2,(1-c.y()/c.w())*height()/2}; z+=c.z()/c.w()/3;
                }
                if (!front || z>=best) continue;
                int pos=0, neg=0;
                for (int k=0;k<3;k++) {
                    QPointF e=q[(k+1)%3]-q[k], d=at-q[k];
                    (e.x()*d.y()-e.y()*d.x()>0?pos:neg)++;
                }
                if (!pos || !neg) { hit=i; best=z; }
            }
        }
        sel=hit; if (changed) changed(); update();
    }
    View() { setAttribute(Qt::WA_AcceptTouchEvents); setMinimumSize(200,200); }
    ~View() override { makeCurrent(); s.objs.clear(); doneCurrent(); }
    QImage render(QSize size) {
        makeCurrent();
        QOpenGLFramebufferObjectFormat f;
        f.setAttachment(QOpenGLFramebufferObject::Depth); f.setSamples(4);
        QImage img;
        { QOpenGLFramebufferObject fbo(size,f);
          if (fbo.isValid()) { fbo.bind(); draw(size,false); img=fbo.toImage(); fbo.release(); } }
        doneCurrent(); return img;
    }
protected:
    QOpenGLShaderProgram pr; QPointF last, start; bool multi=false;
    void initializeGL() override {
        pr.addShaderFromSourceCode(QOpenGLShader::Vertex,
            "attribute vec3 p,n; attribute vec2 t; uniform mat4 mvp; uniform mat3 nm; varying vec3 N; varying vec2 T;"
            "void main(){N=nm*n;T=t;gl_Position=mvp*vec4(p,1.0);}");
        pr.addShaderFromSourceCode(QOpenGLShader::Fragment,
            "\n#ifdef GL_ES\nprecision mediump float;\n#endif\n"
            "varying vec3 N; varying vec2 T; uniform vec3 col,L[4]; uniform float A; uniform bool tx,lit; uniform sampler2D s;"
            "void main(){vec3 c=col; if(tx)c*=texture2D(s,T).rgb;"
            "if(lit){vec3 n=normalize(N); float d=A; for(int i=0;i<4;i++)d+=max(dot(n,L[i]),0.0); c*=d;} gl_FragColor=vec4(c,1.0);}");
        pr.link();
    }
    void draw(QSize size, bool editor) {
        auto *g=context()->functions();
        const Params &p=s.p;
        g->glViewport(0,0,size.width(),size.height());
        g->glClearColor(.36f,.37f,.39f,editor?1:0);
        g->glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        g->glEnable(GL_DEPTH_TEST); g->glDisable(GL_BLEND);
        QMatrix4x4 vp=camera(size);
        pr.bind();
        QVector3D L[4];
        for (int i=0;i<s.lights.size()&&i<4;i++)
            L[i]=QQuaternion::fromEulerAngles(-s.lights[i].y(),s.lights[i].x(),0).rotatedVector({0,0,1})*s.lights[i].z();
        pr.setUniformValueArray("L",L,4); pr.setUniformValue("A",p[10]); pr.setUniformValue("s",0);
        int ip=pr.attributeLocation("p"), in=pr.attributeLocation("n"), it=pr.attributeLocation("t");
        for (int a : {ip,in,it}) pr.enableAttributeArray(a);
        for (int i=0;i<s.objs.size();i++) {
            Obj &o=s.objs[i];
            if (!o.tex.isNull() && !o.gl) {
                o.gl.reset(new QOpenGLTexture(o.tex.mirrored()));
                o.gl->setWrapMode(QOpenGLTexture::Repeat);
            }
            if (o.gl) o.gl->bind();
            QColor c=(editor&&i==sel)?QColor::fromRgbF((o.color.redF()+1)/2,(o.color.greenF()+.6)/2,o.color.blueF()/2):o.color;
            pr.setUniformValue("col",QVector3D(c.redF(),c.greenF(),c.blueF())); pr.setUniformValue("tx",bool(o.gl)); pr.setUniformValue("lit",true);
            pr.setUniformValue("mvp",vp*o.matrix()); pr.setUniformValue("nm",o.matrix().normalMatrix());
            pr.setAttributeArray(ip,o.v.constData(),3,32);
            pr.setAttributeArray(in,o.v.constData()+3,3,32);
            pr.setAttributeArray(it,o.v.constData()+6,2,32);
            g->glDrawArrays(GL_TRIANGLES,0,o.v.size()/8);
        }
        if (editor) {
            QVector<QVector3D> l;
            for (int i=-10;i<=10;i++) l<<QVector3D(i,0,-10)<<QVector3D(i,0,10)<<QVector3D(-10,0,i)<<QVector3D(10,0,i);
            pr.disableAttributeArray(in); pr.disableAttributeArray(it);
            pr.setUniformValue("col",QVector3D(.51f,.52f,.54f)); pr.setUniformValue("tx",false); pr.setUniformValue("lit",false);
            pr.setUniformValue("mvp",vp); pr.setAttributeArray(ip,l.constData());
            g->glDrawArrays(GL_LINES,0,l.size());
        }
        pr.release();
    }
    void paintGL() override { draw(size()*devicePixelRatioF(),true); }
    void zoom(float f) { s.p[2]=qBound(.2f,s.p[2]*f,500.f); update(); }
    void drag(QPointF d, bool pan) {
        if (!pan && mode && sel>=0 && sel<s.objs.size()) {
            Obj &o=s.objs[sel];
            if (mode==1) o.pos+=QQuaternion::fromEulerAngles(-s.p[1],s.p[0],0).rotatedVector(
                QVector3D(d.x(),-d.y(),0)*s.p[2]*.0015f);
            if (mode==2) o.rot={std::fmod(o.rot.x()+float(d.y())*.5f,360.f),std::fmod(o.rot.y()+float(d.x())*.5f,360.f),o.rot.z()};
            if (mode==3) o.scl*=qBound(.8f,1-float(d.y())*.01f,1.2f);
            if (changed) changed();
        } else if (pan) {
            QVector3D m=QQuaternion::fromEulerAngles(-s.p[1],s.p[0],0).rotatedVector(
                QVector3D(-d.x(),d.y(),0)*s.p[2]*.0015f);
            for (int i=0;i<3;i++) s.p[4+i]+=m[i];
        } else { s.p[0]-=d.x()*.4f; s.p[1]=qBound(-89.f,s.p[1]+float(d.y())*.4f,89.f); }
        update();
    }
    void mousePressEvent(QMouseEvent *e) override { last=start=e->position(); }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button()==Qt::LeftButton && QLineF(start,e->position()).length()<6) pick(e->position());
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        drag(e->position()-last, e->buttons()&(Qt::RightButton|Qt::MiddleButton)); last=e->position();
    }
    void wheelEvent(QWheelEvent *e) override { zoom(e->angleDelta().y()>0?.9f:1.1f); }
    bool event(QEvent *e) override {
        if (e->type()==QEvent::TouchBegin) { multi=false; e->accept(); return true; }
        if (e->type()==QEvent::TouchEnd) {
            auto pts=static_cast<QTouchEvent*>(e)->points();
            if (!multi && pts.size()==1 && QLineF(pts[0].pressPosition(),pts[0].position()).length()<12) pick(pts[0].position());
            e->accept(); return true;
        }
        if (e->type()==QEvent::TouchUpdate) {
            auto pts=static_cast<QTouchEvent*>(e)->points();
            if (pts.size()==1) drag(pts[0].position()-pts[0].lastPosition(),false);
            else if (pts.size()>1) {
                multi=true;
                auto &a=pts[0], &b=pts[1];
                qreal now=QLineF(a.position(),b.position()).length(), was=QLineF(a.lastPosition(),b.lastPosition()).length();
                if (now>1) zoom(was/now);
                drag((a.position()-a.lastPosition()+b.position()-b.lastPosition())/2,true);
            }
            return true;
        }
        return QOpenGLWidget::event(e);
    }
};

// Visual clássico: relevos e gradientes cinza.
class Retro : public QProxyStyle {
public:
    Retro() : QProxyStyle("Fusion") {}
    void drawPrimitive(PrimitiveElement e, const QStyleOption *o, QPainter *p, const QWidget *w) const override {
        if (e!=PE_PanelButtonCommand && e!=PE_PanelButtonTool) return QProxyStyle::drawPrimitive(e,o,p,w);
        bool down=o->state&(State_Sunken|State_On);
        QLinearGradient g(o->rect.topLeft(),o->rect.bottomLeft());
        g.setColorAt(0,QColor(down?140:236,down?140:236,down?144:240));
        g.setColorAt(1,QColor(down?182:160,down?182:160,down?186:166));
        QBrush b(g); qDrawShadePanel(p,o->rect,o->palette,down,2,&b);
    }
};
static QIcon icon(const QString &letter) {
    QPixmap m(32,32); m.fill(Qt::transparent); QPainter p(&m);
    QBrush b(QColor(70,90,130)); qDrawShadePanel(&p,m.rect(),QPalette(QColor(160,170,190)),false,3,&b);
    p.setPen(Qt::white); QFont f; f.setBold(true); f.setPixelSize(18); p.setFont(f);
    p.drawText(m.rect(),Qt::AlignCenter,letter); return QIcon(m);
}

class Window : public QMainWindow {
    View *view=new View; QListWidget *list=new QListWidget;
    QList<QDoubleSpinBox*> tr, par; QSplitter *split=new QSplitter; bool busy=false; QSpinBox *light=new QSpinBox; QByteArray saved;
    bool discard() {
        return projectData(view->s)==saved || QMessageBox::question(this,"NocyamModeler","Descartar alterações não salvas?")==QMessageBox::Yes;
    }
    void closeEvent(QCloseEvent *e) override { e->setAccepted(discard()); }
    int chooseCamera() {
        QStringList n; for (int i=0;i<view->s.cams.size();i++) n<<QString("Câmera %1").arg(i+1);
        if (n.isEmpty()) { fail("Nenhuma câmera salva."); return -1; }
        bool ok; QString c=QInputDialog::getItem(this,"Câmeras","Câmera",n,0,false,&ok);
        return ok?n.indexOf(c):-1;
    }
    Obj *cur() { return view->sel>=0 && view->sel<view->s.objs.size() ? &view->s.objs[view->sel] : nullptr; }
    void fail(const QString &m) { QMessageBox::warning(this,"NocyamModeler",m); }
    QDoubleSpinBox *spin(QFormLayout *f,const QString &n,double lo,double hi) {
        auto *s=new QDoubleSpinBox; s->setRange(lo,hi); s->setSingleStep(hi<=5?.1:1); f->addRow(n,s); return s;
    }
    void sync() {
        busy=true;
        Obj *o=cur(); Obj none; Obj &x=o?*o:none;
        for (int i=0;i<9;i++) { tr[i]->setEnabled(o); tr[i]->setValue((i<3?x.pos:i<6?x.rot:x.scl)[i%3]); }
        light->setMaximum(view->s.lights.size());
        QVector3D l=view->s.lights[light->value()-1];
        par[0]->setValue(view->s.p[3]); par[4]->setValue(view->s.p[10]);
        for (int i=0;i<3;i++) par[i+1]->setValue(l[i]);
        busy=false; view->update();
    }
    void refresh(int sel) {
        QSignalBlocker b(list); list->clear();
        for (const Obj &o : view->s.objs) list->addItem(o.name);
        view->sel=sel; list->setCurrentRow(sel); sync();
    }
    void add(const Obj &o) { view->s.objs<<o; refresh(view->s.objs.size()-1); }
    void remove() {
        if (!cur()) return;
        view->makeCurrent(); view->s.objs.removeAt(view->sel); view->doneCurrent(); refresh(-1);
    }
    void reset(const Scene &s) { view->makeCurrent(); view->s=s; view->doneCurrent(); refresh(-1); }
    void open() {
        if (!discard()) return;
        QString f=QFileDialog::getOpenFileName(this,"Abrir projeto .ncm"); if (f.isEmpty()) return;
        Scene s; if (loadProject(s,f)) { reset(s); saved=projectData(view->s); } else fail("Projeto inválido.");
    }
    void save() {
        QString f=QFileDialog::getSaveFileName(this,"Salvar projeto","cena.ncm");
        if (f.isEmpty()) return;
        if (saveProject(view->s,f)) saved=projectData(view->s); else fail("Não foi possível salvar.");
    }
    void import() {
        QStringList f=QFileDialog::getOpenFileNames(this,"Selecione OBJ + MTL + texturas");
        if (f.isEmpty()) return;
        QString err; if (!importObj(view->s,f,err)) fail(err); else refresh(view->s.objs.size()-1);
    }
    void exportObj() {
        QString path=QFileDialog::getSaveFileName(this,"Exportar OBJ","modelo.obj"); if (path.isEmpty()) return;
        QString base=QFileInfo(path).completeBaseName().replace(' ','_');
        if (base.isEmpty()) base="modelo";
        QTemporaryDir dir;
        if (!exportScene(view->s,dir.path(),base)) return fail("Falha ao exportar (a cena está vazia?).");
        bool ok=true;
        for (const QString &name : QDir(dir.path()).entryList(QDir::Files)) {
            QFile f(dir.filePath(name)); ok=ok && f.open(QIODevice::ReadOnly);
            QString to=name.endsWith(".obj")?path:QString();
#ifdef Q_OS_ANDROID
            if (to.isEmpty()) to=QFileDialog::getSaveFileName(this,"Salvar "+name,name);
#else
            if (to.isEmpty()) to=QFileInfo(path).dir().filePath(name);
#endif
            ok=ok && !to.isEmpty() && writeFile(to,f.readAll());
        }
        if (!ok) fail("Exportação incompleta.");
    }
    void renderDialog() {
        QDialog d(this); d.setWindowTitle("Renderizar imagem");
        auto *f=new QFormLayout(&d);
        auto *preset=new QComboBox, *bg=new QComboBox;
        preset->addItems({"1280x720","1920x1080","1080x1080","1080x1920","1280x960","3840x2160"});
        bg->addItems({"Transparente","Cor sólida","Imagem"});
        auto *w=new QSpinBox, *h=new QSpinBox;
        for (auto *s : {w,h}) s->setRange(16,4096);
        w->setValue(1280); h->setValue(720);
        auto *pick=new QPushButton("Escolher cor / imagem..."), *go=new QPushButton("Visualizar"), *out=new QPushButton("Exportar PNG...");
        auto *prev=new QLabel; prev->setAlignment(Qt::AlignCenter); prev->setMinimumSize(280,200);
        f->addRow("Formato",preset); f->addRow("Largura",w); f->addRow("Altura",h); f->addRow("Fundo",bg);
        f->addRow(pick); f->addRow(go); f->addRow(prev); f->addRow(out);
        QColor color(90,100,120); QImage back, result;
        auto make=[&]{
            QImage fg=view->render({w->value(),h->value()});
            if (fg.isNull()) { fail("Resolução não suportada."); return; }
            result=QImage(fg.size(),QImage::Format_ARGB32_Premultiplied);
            result.fill(bg->currentIndex()==1?color:QColor(Qt::transparent));
            QPainter p(&result);
            if (bg->currentIndex()==2 && !back.isNull()) {
                QImage b=back.scaled(fg.size(),Qt::KeepAspectRatioByExpanding,Qt::SmoothTransformation);
                p.drawImage((fg.width()-b.width())/2,(fg.height()-b.height())/2,b);
            }
            p.drawImage(0,0,fg); p.end();
            QImage show=result.scaled(280,200,Qt::KeepAspectRatio,Qt::SmoothTransformation);
            QImage check(show.size(),QImage::Format_ARGB32_Premultiplied); QPainter c(&check);
            for (int y=0;y<show.height();y+=10) for (int x=0;x<show.width();x+=10)
                c.fillRect(x,y,10,10,(x+y)/10%2?Qt::gray:Qt::white);
            c.drawImage(0,0,show); c.end(); prev->setPixmap(QPixmap::fromImage(check));
        };
        connect(preset,&QComboBox::currentTextChanged,&d,[&](const QString &t){
            w->setValue(t.section('x',0,0).toInt()); h->setValue(t.section('x',1).toInt()); });
        connect(pick,&QPushButton::clicked,&d,[&]{
            if (bg->currentIndex()==1) { QColor c=QColorDialog::getColor(color,&d); if (c.isValid()) color=c; }
            if (bg->currentIndex()==2) { QString n=QFileDialog::getOpenFileName(&d,"Imagem de fundo"); if (!n.isEmpty()) back.load(n); }
            make(); });
        connect(go,&QPushButton::clicked,&d,make);
        connect(out,&QPushButton::clicked,&d,[&]{
            make(); if (result.isNull()) return;
            QString n=QFileDialog::getSaveFileName(&d,"Exportar PNG","render.png");
            if (!n.isEmpty() && !writeFile(n,png(result))) fail("Falha ao salvar o PNG."); });
        make();
#ifdef Q_OS_ANDROID
        d.setWindowState(Qt::WindowMaximized);
#endif
        d.exec();
    }
    void resizeEvent(QResizeEvent *e) override {
        QMainWindow::resizeEvent(e); split->setOrientation(width()<height()?Qt::Vertical:Qt::Horizontal);
    }
public:
    Window() {
        setWindowTitle("NocyamModeler");
        auto *bar=addToolBar("Ferramentas"); bar->setMovable(false); bar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        auto act=[&](QMenu *m,const QString &text,const QString &ic,auto fn,bool tool=false) {
            QAction *a=m->addAction(icon(ic),text); connect(a,&QAction::triggered,this,fn); if (tool) bar->addAction(a);
        };
        QMenu *file=menuBar()->addMenu("Arquivo"), *obj=menuBar()->addMenu("Objeto"), *ren=menuBar()->addMenu("Render");
        act(file,"Nova cena","N",[this]{ if (discard()) { reset(Scene()); saved=projectData(view->s); } });
        act(file,"Abrir","A",[this]{ open(); },true);
        act(file,"Salvar","S",[this]{ save(); },true);
        act(file,"Importar OBJ","I",[this]{ import(); },true);
        act(file,"Exportar OBJ","E",[this]{ exportObj(); });
        const QStringList names{"Cubo","Esfera","Cilindro","Plano"};
        for (int i=0;i<4;i++) act(obj,names[i],names[i].mid(i==2?1:0,1).toUpper(),[this,i]{ add(primitive(i)); },true);
        act(obj,"Duplicar","D",[this]{ if (Obj *o=cur()) { Obj c=*o; c.gl.reset(); c.pos+=QVector3D(1,0,0); add(c); } });
        act(obj,"Excluir","X",[this]{ remove(); },true);
        act(obj,"Renomear","R",[this]{ if (Obj *o=cur()) { QString n=QInputDialog::getText(this,"Renomear","Nome",QLineEdit::Normal,o->name);
            if (!n.isEmpty()) { o->name=n; refresh(view->sel); } } });
        act(obj,"Cor do material","C",[this]{ if (Obj *o=cur()) { QColor c=QColorDialog::getColor(o->color,this); if (c.isValid()) { o->color=c; view->update(); } } });
        act(obj,"Textura","T",[this]{ if (!cur()) return;
            QString n=QFileDialog::getOpenFileName(this,"Textura"); if (n.isEmpty()) return;
            QImage t(n); if (t.isNull()) return fail("Imagem inválida.");
            view->makeCurrent(); cur()->tex=t; cur()->gl.reset(); view->doneCurrent(); view->update(); });
        act(ren,"Renderizar...","F",[this]{ renderDialog(); },true);

        QMenu *cam=menuBar()->addMenu("Câmera e luz");
        act(cam,"Salvar câmera atual","+",[this]{ view->s.cams<<view->s.p; });
        act(cam,"Usar câmera","U",[this]{ int i=chooseCamera(); if (i<0) return;
            Params c=view->s.cams[i]; for (int k=0;k<7;k++) view->s.p[k]=c[k]; sync(); });
        act(cam,"Excluir câmera","-",[this]{ int i=chooseCamera(); if (i>=0) view->s.cams.removeAt(i); });
        act(cam,"Adicionar luz","L",[this]{ if (view->s.lights.size()>=4) return fail("Máximo de 4 luzes.");
            view->s.lights<<QVector3D(-60,20,.5f); light->setMaximum(view->s.lights.size()); light->setValue(view->s.lights.size()); });
        act(cam,"Excluir luz","X",[this]{ if (view->s.lights.size()<2) return;
            view->s.lights.removeAt(light->value()-1); sync(); sync(); });
        bar->addSeparator();
        auto *group=new QActionGroup(this);
        const QStringList modes{"Órbita","Mover","Girar","Escalar"};
        for (int i=0;i<4;i++) {
            QAction *a=bar->addAction(icon(QString("OMGE").mid(i,1)),modes[i]);
            a->setCheckable(true); a->setChecked(!i); group->addAction(a);
            connect(a,&QAction::triggered,this,[this,i]{ view->mode=i; });
        }
        view->changed=[this]{ QSignalBlocker b(list); list->setCurrentRow(view->sel); sync(); };

        auto *panel=new QWidget; auto *f=new QFormLayout(panel);
        list->setMinimumHeight(100); f->addRow(list);
        for (QString g : {"Posição ","Rotação ","Escala "}) for (QString a : {"X","Y","Z"}) {
            bool sc=g.startsWith('E'), ro=g.startsWith('R');
            tr<<spin(f,g+a,sc?.01:ro?-360:-1000,ro?360:1000);
        }
        light->setRange(1,1); f->addRow("Luz nº",light);
        par<<spin(f,"Campo de visão",10,120)<<spin(f,"Luz: direção",-180,180)<<spin(f,"Luz: altura",-90,90)
           <<spin(f,"Luz: intensidade",0,3)<<spin(f,"Luz ambiente",0,1);
        for (int i=0;i<9;i++) connect(tr[i],&QDoubleSpinBox::valueChanged,this,[this,i](double v){
            if (busy||!cur()) return;
            QVector3D &t=i<3?cur()->pos:i<6?cur()->rot:cur()->scl; t[i%3]=v; view->update(); });
        for (int i=0;i<par.size();i++) connect(par[i],&QDoubleSpinBox::valueChanged,this,[this,i](double v){
            if (busy) return;
            if (i==0) view->s.p[3]=v; else if (i==4) view->s.p[10]=v; else view->s.lights[light->value()-1][i-1]=v;
            view->update(); });
        connect(light,&QSpinBox::valueChanged,this,[this]{ if (!busy) sync(); });
        connect(list,&QListWidget::currentRowChanged,this,[this](int r){ view->sel=r; sync(); });
        auto *scroll=new QScrollArea; scroll->setWidget(panel); scroll->setWidgetResizable(true);
        QScroller::grabGesture(scroll->viewport(),QScroller::TouchGesture);
        split->addWidget(view); split->addWidget(scroll); split->setStretchFactor(0,3); split->setStretchFactor(1,1);
        setCentralWidget(split);
        add(primitive(0)); saved=projectData(view->s);
    }
};

int main(int argc,char **argv) {
    QSurfaceFormat f; f.setDepthBufferSize(24); f.setSamples(4); QSurfaceFormat::setDefaultFormat(f);
    QApplication app(argc,argv);
    app.setStyle(new Retro);
    app.setPalette(QPalette(QColor(192,192,196)));
    Window w;
#ifdef Q_OS_ANDROID
    w.showMaximized();
#else
    w.resize(1100,720); w.show();
#endif
    return app.exec();
}
