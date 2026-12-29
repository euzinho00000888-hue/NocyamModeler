#include "scene.h"
#include "ui.h"

class View : public QOpenGLWidget {
public:
    Scene s; int sel=-1, mode=0; // 0 órbita, 1 mover, 2 girar, 3 escalar
    std::function<void()> changed;
    QList<QList<Obj>> past, future; bool moved=false;
    void checkpoint() {
        makeCurrent(); past<<s.objs; if (past.size()>40) past.removeFirst(); future.clear(); doneCurrent();
    }
    void step(bool back) {
        auto &from=back?past:future, &to=back?future:past;
        if (from.isEmpty()) return;
        makeCurrent(); to<<s.objs; s.objs=from.takeLast(); doneCurrent(); sel=-1; update();
    }
    void forget() { makeCurrent(); past.clear(); future.clear(); doneCurrent(); }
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
    ~View() override { makeCurrent(); s.objs.clear(); past.clear(); future.clear(); doneCurrent(); }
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
    int axis=-1; // alça arrastada: 0..2 eixos X/Y/Z, 3 centro
    bool toScreen(QVector3D w, QPointF &out) const {
        QVector4D c=camera(size())*QVector4D(w,1);
        if (c.w()<=0) return false;
        out={(c.x()/c.w()+1)*width()/2,(1-c.y()/c.w())*height()/2}; return true;
    }
    Obj *target() { return mode && sel>=0 && sel<s.objs.size() ? &s.objs[sel] : nullptr; }
    QVector3D eye() const {
        return QVector3D(s.p[4],s.p[5],s.p[6])+QQuaternion::fromEulerAngles(-s.p[1],s.p[0],0).rotatedVector({0,0,s.p[2]});
    }
    float reach(const Obj &o) const { return (eye()-o.pos).length()*std::tan(s.p[3]*float(M_PI)/360)*.36f; }
    QVector3D axisDir(const Obj &o, int i) const {
        QVector3D a; a[i]=1;
        return mode==3 ? QQuaternion::fromEulerAngles(o.rot).rotatedVector(a) : a; // escala usa eixos do objeto
    }
    QPolygonF handle(const Obj &o, int i) const {
        QPolygonF line; QPointF q; const float len=reach(o);
        if (mode!=2) {
            for (float t : {0.f,1.f}) if (toScreen(o.pos+axisDir(o,i)*len*t,q)) line<<q;
        } else for (int k=0;k<=48;k++) {
            float a=k*float(M_PI)/24; QVector3D v; v[(i+1)%3]=std::cos(a); v[(i+2)%3]=std::sin(a);
            if (toScreen(o.pos+v*len,q)) line<<q;
        }
        return line;
    }
    int handleAt(QPointF at) {
        Obj *o=target(); QPointF c;
        if (!o || !toScreen(o->pos,c)) return -1;
        if (mode!=2 && QLineF(at,c).length()<18) return 3;
        int found=-1; double best=18;
        for (int i=0;i<3;i++) {
            QPolygonF l=handle(*o,i);
            for (int k=0;k+1<l.size();k++) {
                QPointF e=l[k+1]-l[k], d=at-l[k];
                double n=QPointF::dotProduct(e,e), t=n>0?qBound(0.,QPointF::dotProduct(d,e)/n,1.):0;
                double dist=QLineF(at,l[k]+e*t).length();
                if (dist<best) { best=dist; found=i; }
            }
        }
        return found;
    }
    void dragHandle(QPointF d, QPointF at) {
        Obj *o=target(); QPointF c,tip;
        if (!o || !toScreen(o->pos,c)) return;
        if (!moved) { checkpoint(); moved=true; o=target(); }
        if (axis==3) {
            if (mode==1) o->pos+=QQuaternion::fromEulerAngles(-s.p[1],s.p[0],0).rotatedVector(
                QVector3D(d.x(),-d.y(),0)*(reach(*o)/qMax(1.,height()*.18)));
            else o->scl*=qBound(.8f,1+float(d.x()-d.y())*.006f,1.2f);
        } else if (mode==2) {
            double turn=std::remainder(std::atan2(at.y()-c.y(),at.x()-c.x())
                -std::atan2(at.y()-d.y()-c.y(),at.x()-d.x()-c.x()),2*M_PI)*180/M_PI;
            QVector3D a=axisDir(*o,axis);
            if (QVector3D::dotProduct(a,eye()-o->pos)>0) turn=-turn;
            o->rot=(QQuaternion::fromAxisAndAngle(a,float(turn))*QQuaternion::fromEulerAngles(o->rot)).toEulerAngles();
        } else {
            float len=reach(*o);
            if (!toScreen(o->pos+axisDir(*o,axis)*len,tip)) return;
            QPointF v=tip-c; double n=QPointF::dotProduct(v,v);
            if (n<64) return; // eixo apontando para a câmera
            float moved=float(QPointF::dotProduct(d,v)/n);
            if (mode==1) o->pos+=axisDir(*o,axis)*moved*len;
            else o->scl[axis]=qMax(.01f,o->scl[axis]*qBound(.5f,1+moved,1.5f));
        }
        if (changed) changed();
    }
    void drawGizmo() {
        Obj *o=target(); QPointF c;
        if (!o || !toScreen(o->pos,c)) return;
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
        const QColor colors[3]{QColor("#ff5d5d"),QColor("#63d471"),QColor("#4d9dff")};
        for (int i=0;i<3;i++) {
            QPolygonF l=handle(*o,i); if (l.size()<2) continue;
            QColor col=axis==i?QColor("#ffe066"):colors[i];
            p.setPen(QPen(col,axis==i?6:4,Qt::SolidLine,Qt::RoundCap)); p.drawPolyline(l);
            if (mode==2) continue;
            p.setPen(Qt::NoPen); p.setBrush(col);
            if (mode==1) p.drawEllipse(l.last(),9,9); else p.drawRect(QRectF(l.last()-QPointF(8,8),QSizeF(16,16)));
            p.setBrush(Qt::NoBrush);
        }
        if (mode!=2) { p.setPen(QPen(QColor("#1b1e24"),2)); p.setBrush(QColor("#ffffff")); p.drawEllipse(c,9,9); }
    }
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
        g->glClearColor(.14f,.16f,.20f,editor?1:0);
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
            pr.setUniformValue("col",QVector3D(.27f,.30f,.36f)); pr.setUniformValue("tx",false); pr.setUniformValue("lit",false);
            pr.setUniformValue("mvp",vp); pr.setAttributeArray(ip,l.constData());
            g->glDrawArrays(GL_LINES,0,l.size());
        }
        pr.disableAttributeArray(ip); pr.disableAttributeArray(in); pr.disableAttributeArray(it);
        pr.release();
    }
    void paintGL() override {
        draw(size()*devicePixelRatioF(),true);
        context()->functions()->glDisable(GL_DEPTH_TEST);
        drawGizmo();
    }
    void zoom(float f) { s.p[2]=qBound(.2f,s.p[2]*f,500.f); update(); }
    void drag(QPointF d, bool pan) {
        if (pan) {
            QVector3D m=QQuaternion::fromEulerAngles(-s.p[1],s.p[0],0).rotatedVector(
                QVector3D(-d.x(),d.y(),0)*s.p[2]*.0015f);
            for (int i=0;i<3;i++) s.p[4+i]+=m[i];
        } else { s.p[0]-=d.x()*.4f; s.p[1]=qBound(-89.f,s.p[1]+float(d.y())*.4f,89.f); }
        update();
    }
    void mousePressEvent(QMouseEvent *e) override {
        last=start=e->position(); moved=false; axis=e->button()==Qt::LeftButton?handleAt(start):-1; update();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (axis<0 && e->button()==Qt::LeftButton && QLineF(start,e->position()).length()<6) pick(e->position());
        axis=-1; update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (axis>=0) { dragHandle(e->position()-last,e->position()); update(); }
        else drag(e->position()-last, e->buttons()&(Qt::RightButton|Qt::MiddleButton));
        last=e->position();
    }
    void wheelEvent(QWheelEvent *e) override { zoom(e->angleDelta().y()>0?.9f:1.1f); }
    bool event(QEvent *e) override {
        if (e->type()==QEvent::TouchBegin) {
            multi=false; moved=false; axis=handleAt(static_cast<QTouchEvent*>(e)->points()[0].position()); update(); e->accept(); return true;
        }
        if (e->type()==QEvent::TouchCancel) { axis=-1; update(); return true; }
        if (e->type()==QEvent::TouchEnd) {
            auto pts=static_cast<QTouchEvent*>(e)->points();
            if (axis<0 && !multi && pts.size()==1 && QLineF(pts[0].pressPosition(),pts[0].position()).length()<12) pick(pts[0].position());
            axis=-1; update(); e->accept(); return true;
        }
        if (e->type()==QEvent::TouchUpdate) {
            auto pts=static_cast<QTouchEvent*>(e)->points();
            if (pts.size()==1 && axis>=0) { dragHandle(pts[0].position()-pts[0].lastPosition(),pts[0].position()); update(); }
            else if (pts.size()==1) drag(pts[0].position()-pts[0].lastPosition(),false);
            else if (pts.size()>1) {
                multi=true; axis=-1;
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

class Window : public QMainWindow {
    View *view=new View; QListWidget *list=new QListWidget;
    QList<QSlider*> par; QSplitter *split=new QSplitter; bool busy=false; QComboBox *light=new QComboBox; QByteArray saved;
    QStackedWidget *pages=new QStackedWidget; QListWidget *cards=new QListWidget; QToolBar *bar=nullptr, *modeBar=nullptr; QString path;
    static QString folder() {
        QString d=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)+"/projetos";
        QDir().mkpath(d); return d;
    }
    static QString freePath(QString name) {
        name=name.trimmed().replace(QRegularExpression("[\\\\/:*?\"<>|]"),"-");
        if (name.isEmpty()) name="Projeto";
        QString f=folder()+"/"+name+".ncm";
        for (int i=2;QFile::exists(f);i++) f=folder()+"/"+name+QString(" %1.ncm").arg(i);
        return f;
    }
    static QString thumb(const QString &f) { return f.chopped(4)+".png"; }
    bool saveCurrent() {
        if (path.isEmpty()) return true;
        const QByteArray data=projectData(view->s);
        if (data!=saved) {
            QSaveFile f(path);
            if (!f.open(QIODevice::WriteOnly) || f.write(data)!=data.size() || !f.commit()) { fail("Não foi possível salvar o projeto."); return false; }
            saved=data;
        }
        QImage fg=view->render({480,300});
        if (!fg.isNull()) {
            QImage img(fg.size(),QImage::Format_RGB32); img.fill(QColor("#2f3541"));
            QPainter p(&img); p.drawImage(0,0,fg); p.end(); img.save(thumb(path));
        }
        return true;
    }
    void showHome() {
        cards->clear();
        for (const QFileInfo &i : QDir(folder()).entryInfoList({"*.ncm"},QDir::Files,QDir::Time)) {
            QPixmap pm(thumb(i.filePath()));
            if (pm.isNull()) { pm=QPixmap(480,300); pm.fill(QColor("#2f3541")); }
            auto *it=new QListWidgetItem(QIcon(pm),i.completeBaseName()+"\n"+i.lastModified().toString("dd/MM/yyyy HH:mm"),cards);
            it->setData(Qt::UserRole,i.filePath());
        }
        if (cards->count()) cards->setCurrentRow(0);
        path.clear(); menuBar()->hide(); bar->hide(); modeBar->hide(); pages->setCurrentIndex(0);
    }
    void openProject(const QString &f) {
        Scene s; if (!loadProject(s,f)) return fail("Projeto inválido.");
        path=f; reset(s); saved=projectData(view->s); if (!view->s.objs.isEmpty()) refresh(0);
        menuBar()->show(); bar->show(); modeBar->show(); pages->setCurrentIndex(1);
        setWindowTitle(QFileInfo(f).completeBaseName()+" - NocyamModeler");
    }
    void newProject() {
        bool ok; QString n=QInputDialog::getText(this,"Novo projeto","Nome",QLineEdit::Normal,"Meu projeto",&ok);
        if (!ok) return;
        Scene s; s.objs<<primitive(0); QString f=freePath(n);
        if (saveProject(s,f)) openProject(f); else fail("Não foi possível criar o projeto.");
    }
    void importProject() {
        QString f=QFileDialog::getOpenFileName(this,"Abrir projeto .ncm"); if (f.isEmpty()) return;
        Scene s; if (!loadProject(s,f)) return fail("Projeto inválido.");
        QString to=freePath(QFileInfo(f).completeBaseName());
        if (saveProject(s,to)) openProject(to); else fail("Não foi possível salvar.");
    }
    QString chosen() const { return cards->currentItem()?cards->currentItem()->data(Qt::UserRole).toString():QString(); }
    QWidget *homePage() {
        auto *page=new QWidget; auto *v=new QVBoxLayout(page); v->setContentsMargins(24,24,24,24); v->setSpacing(16);
        auto *title=new QLabel("Seus projetos"); title->setObjectName("title"); v->addWidget(title);
        auto *top=new QHBoxLayout; v->addLayout(top); v->addWidget(cards,1);
        auto *bottom=new QHBoxLayout; v->addLayout(bottom); auto *extra=new QHBoxLayout; v->addLayout(extra);
        auto button=[&](QHBoxLayout *l,const QString &t,auto fn) {
            auto *b=new QPushButton(t); l->addWidget(b); connect(b,&QPushButton::clicked,this,fn); return b;
        };
        button(top,"Novo projeto",[this]{ newProject(); })->setObjectName("primary");
        button(top,"Importar .ncm",[this]{ importProject(); }); top->addStretch();
        button(bottom,"Abrir",[this]{ if (!chosen().isEmpty()) openProject(chosen()); });
        button(bottom,"Renomear",[this]{
            QString f=chosen(); if (f.isEmpty()) return;
            QString old=QFileInfo(f).completeBaseName();
            QString n=QInputDialog::getText(this,"Renomear","Nome",QLineEdit::Normal,old);
            if (n.isEmpty() || n==old) return;
            QString to=freePath(n);
            if (QFile::rename(f,to)) QFile::rename(thumb(f),thumb(to)); else fail("Não foi possível renomear.");
            showHome(); });
        button(extra,"Duplicar",[this]{
            QString f=chosen(); if (f.isEmpty()) return;
            QString to=freePath(QFileInfo(f).completeBaseName()+" cópia");
            if (QFile::copy(f,to)) QFile::copy(thumb(f),thumb(to)); else fail("Não foi possível duplicar.");
            showHome(); });
        button(extra,"Excluir",[this]{
            QString f=chosen(); if (f.isEmpty()) return;
            if (QMessageBox::question(this,"Excluir projeto","Excluir \""+QFileInfo(f).completeBaseName()+"\" para sempre?")!=QMessageBox::Yes) return;
            QFile::remove(f); QFile::remove(thumb(f)); showHome(); });
        bottom->addStretch(); extra->addStretch();
        cards->setViewMode(QListView::IconMode); cards->setIconSize({240,150}); cards->setGridSize({264,212});
        cards->setResizeMode(QListView::Adjust); cards->setMovement(QListView::Static);
        cards->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        QScroller::grabGesture(cards->viewport(),QScroller::TouchGesture);
        connect(cards,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem *i){ openProject(i->data(Qt::UserRole).toString()); });
        return page;
    }
    void closeEvent(QCloseEvent *e) override {
        e->setAccepted(saveCurrent() || QMessageBox::question(this,"NocyamModeler","Fechar sem salvar?")==QMessageBox::Yes);
    }
    int chooseCamera() {
        QStringList n; for (int i=0;i<view->s.cams.size();i++) n<<QString("Câmera %1").arg(i+1);
        if (n.isEmpty()) { fail("Nenhuma câmera salva."); return -1; }
        bool ok; QString c=QInputDialog::getItem(this,"Câmeras","Câmera",n,0,false,&ok);
        return ok?n.indexOf(c):-1;
    }
    Obj *cur() { return view->sel>=0 && view->sel<view->s.objs.size() ? &view->s.objs[view->sel] : nullptr; }
    void fail(const QString &m) { QMessageBox::warning(this,"NocyamModeler",m); }
    QSlider *slider(QFormLayout *f,const QString &n,double lo,double hi) {
        auto *s=new QSlider(Qt::Horizontal); s->setRange(qRound(lo*100),qRound(hi*100)); s->setMinimumHeight(28); f->addRow(n,s); return s;
    }
    void sync() {
        busy=true;
        const int count=view->s.lights.size(), i=qBound(0,light->currentIndex(),count-1);
        light->clear(); for (int k=0;k<count;k++) light->addItem(QString("Luz %1").arg(k+1));
        light->setCurrentIndex(i);
        QVector3D l=view->s.lights[i];
        const float values[5]{view->s.p[3],l.x(),l.y(),l.z(),view->s.p[10]};
        for (int k=0;k<5;k++) par[k]->setValue(qRound(values[k]*100));
        busy=false; view->update();
    }
    void refresh(int sel) {
        QSignalBlocker b(list); list->clear();
        for (const Obj &o : view->s.objs) list->addItem(o.name);
        view->sel=sel; list->setCurrentRow(sel); sync();
    }
    void add(const Obj &o) { view->checkpoint(); view->s.objs<<o; refresh(view->s.objs.size()-1); }
    void remove() {
        if (!cur()) return;
        view->checkpoint(); view->makeCurrent(); view->s.objs.removeAt(view->sel); view->doneCurrent(); refresh(-1);
    }
    void reset(const Scene &s) { view->makeCurrent(); view->s=s; view->doneCurrent(); view->forget(); refresh(-1); }
    void save() { saveCurrent(); }
    void exportProject() {
        QString f=QFileDialog::getSaveFileName(this,"Exportar cópia do projeto",QFileInfo(path).fileName());
        if (!f.isEmpty() && !saveProject(view->s,f)) fail("Não foi possível salvar.");
    }
    void import() {
        QStringList f=QFileDialog::getOpenFileNames(this,"Selecione OBJ + MTL + texturas");
        if (f.isEmpty()) return;
        view->checkpoint();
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
        bar=addToolBar("Ferramentas"); bar->setMovable(false); bar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        auto act=[&](QMenu *m,const QString &text,const QString &ic,auto fn,bool tool=false) {
            QAction *a=m->addAction(icon(ic),text); connect(a,&QAction::triggered,this,fn); if (tool) bar->addAction(a);
        };
        QMenu *file=menuBar()->addMenu("Arquivo"), *obj=menuBar()->addMenu("Objeto"), *ren=menuBar()->addMenu("Render");
        act(file,"Projetos","home",[this]{ if (saveCurrent()) showHome(); },true);
        act(file,"Salvar","save",[this]{ save(); },true);
        act(file,"Exportar cópia .ncm","out",[this]{ exportProject(); });
        act(file,"Importar OBJ","in",[this]{ import(); },true);
        act(file,"Exportar OBJ","out",[this]{ exportObj(); });
        act(obj,"Desfazer","undo",[this]{ view->step(true); refresh(-1); },true);
        act(obj,"Refazer","redo",[this]{ view->step(false); refresh(-1); },true);
        const QStringList names{"Cubo","Esfera","Cilindro","Plano","Cone","Rosca"};
        for (int i=0;i<6;i++) act(obj,names[i],QStringList{"cube","sphere","cyl","plane","cone","torus"}[i],[this,i]{ add(primitive(i)); },true);
        act(obj,"Duplicar","add",[this]{ if (Obj *o=cur()) { Obj c=*o; c.gl.reset(); c.pos+=QVector3D(1,0,0); add(c); } });
        act(obj,"Excluir","del",[this]{ remove(); },true);
        act(obj,"Renomear","add",[this]{ if (Obj *o=cur()) { QString n=QInputDialog::getText(this,"Renomear","Nome",QLineEdit::Normal,o->name);
            if (!n.isEmpty()) { view->checkpoint(); cur()->name=n; refresh(view->sel); } } });
        act(obj,"Cor do material","add",[this]{ if (Obj *o=cur()) { QColor c=QColorDialog::getColor(o->color,this); if (c.isValid()) { view->checkpoint(); cur()->color=c; view->update(); } } });
        act(obj,"Textura","add",[this]{ if (!cur()) return;
            QString n=QFileDialog::getOpenFileName(this,"Textura"); if (n.isEmpty()) return;
            QImage t(n); if (t.isNull()) return fail("Imagem inválida.");
            view->checkpoint(); view->makeCurrent(); cur()->tex=t; cur()->gl.reset(); view->doneCurrent(); view->update(); });
        act(ren,"Renderizar...","render",[this]{ renderDialog(); },true);

        QMenu *cam=menuBar()->addMenu("Câmera e luz");
        auto look=[this](float yaw,float pitch){ view->s.p[0]=yaw; view->s.p[1]=pitch; view->update(); };
        act(cam,"Vista de frente","render",[look]{ look(0,0); });
        act(cam,"Vista de lado","render",[look]{ look(90,0); });
        act(cam,"Vista de cima","render",[look]{ look(0,89); });
        act(cam,"Centralizar no objeto","move",[this]{ if (Obj *o=cur()) { for (int i=0;i<3;i++) view->s.p[4+i]=o->pos[i]; view->update(); } });
        act(cam,"Salvar câmera atual","add",[this]{ view->s.cams<<view->s.p; });
        act(cam,"Usar câmera","render",[this]{ int i=chooseCamera(); if (i<0) return;
            Params c=view->s.cams[i]; for (int k=0;k<7;k++) view->s.p[k]=c[k]; sync(); });
        act(cam,"Excluir câmera","del",[this]{ int i=chooseCamera(); if (i>=0) view->s.cams.removeAt(i); });
        act(cam,"Adicionar luz","add",[this]{ if (view->s.lights.size()>=4) return fail("Máximo de 4 luzes.");
            view->s.lights<<QVector3D(-60,20,.5f); sync(); light->setCurrentIndex(view->s.lights.size()-1); });
        act(cam,"Excluir luz","del",[this]{ if (view->s.lights.size()<2) return;
            view->s.lights.removeAt(light->currentIndex()); sync(); });
        modeBar=new QToolBar("Modos"); addToolBar(Qt::BottomToolBarArea,modeBar);
        modeBar->setMovable(false); modeBar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        auto *group=new QActionGroup(this);
        const QStringList modes{"Órbita","Mover","Girar","Escalar"};
        for (int i=0;i<4;i++) {
            QAction *a=modeBar->addAction(icon(QStringList{"orbit","move","rotate","scale"}[i]),modes[i]);
            a->setCheckable(true); a->setChecked(!i); group->addAction(a);
            connect(a,&QAction::triggered,this,[this,i]{ view->mode=i; view->update(); });
        }
        view->changed=[this]{ QSignalBlocker b(list); list->setCurrentRow(view->sel); sync(); };

        auto *panel=new QWidget; auto *f=new QFormLayout(panel);
        list->setMinimumHeight(100); f->addRow(list);
        f->addRow("Luz",light);
        par<<slider(f,"Campo de visão",10,120)<<slider(f,"Direção da luz",-180,180)<<slider(f,"Altura da luz",-90,90)
           <<slider(f,"Intensidade",0,3)<<slider(f,"Luz ambiente",0,1);
        f->setRowWrapPolicy(QFormLayout::WrapAllRows);
        for (int i=0;i<par.size();i++) connect(par[i],&QSlider::valueChanged,this,[this,i](int raw){
            if (busy) return;
            const float v=raw/100.f;
            if (i==0) view->s.p[3]=v; else if (i==4) view->s.p[10]=v; else view->s.lights[light->currentIndex()][i-1]=v;
            view->update(); });
        connect(light,&QComboBox::currentIndexChanged,this,[this]{ if (!busy) sync(); });
        connect(list,&QListWidget::currentRowChanged,this,[this](int r){ view->sel=r; sync(); });
        auto *scroll=new QScrollArea; scroll->setWidget(panel); scroll->setWidgetResizable(true);
        QScroller::grabGesture(scroll->viewport(),QScroller::TouchGesture);
        split->addWidget(view); split->addWidget(scroll); split->setStretchFactor(0,3); split->setStretchFactor(1,1);
        pages->addWidget(homePage()); pages->addWidget(split); setCentralWidget(pages);
        connect(qApp,&QGuiApplication::applicationStateChanged,this,[this](Qt::ApplicationState st){
            if (st==Qt::ApplicationSuspended) saveCurrent(); });
        showHome();
    }
};

int main(int argc,char **argv) {
    QSurfaceFormat f; f.setDepthBufferSize(24); f.setSamples(4); QSurfaceFormat::setDefaultFormat(f);
    QApplication app(argc,argv);
    app.setApplicationName("NocyamModeler");
    applyTheme(app);
    Window w;
#ifdef Q_OS_ANDROID
    w.showMaximized();
#else
    w.resize(1100,720); w.show();
#endif
    return app.exec();
}
