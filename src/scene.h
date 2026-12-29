#pragma once
#include <QtWidgets>
#include <QtOpenGL>
#include <QOpenGLWidget>
#include <assimp/Importer.hpp>
#include <assimp/Exporter.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

struct Obj {
    QString name;
    QVector<float> v; // x y z nx ny nz u v
    QColor color{180,180,185};
    QImage tex;
    QVector3D pos, rot, scl{1,1,1};
    QSharedPointer<QOpenGLTexture> gl;
    QMatrix4x4 matrix() const {
        QMatrix4x4 m; m.translate(pos);
        m.rotate(QQuaternion::fromEulerAngles(rot)); m.scale(scl); return m;
    }
};
// yaw, pitch, dist, fov, alvo xyz, luz yaw, luz pitch, intensidade, ambiente
using Params = std::array<float,11>;
const Params defaults{35,25,8,45, 0,0,0, 40,50,0.8f,0.3f};
struct Scene { QList<Obj> objs; Params p = defaults; QList<QVector3D> lights{{40,50,.8f}}; QList<Params> cams; };

inline void vert(Obj &o, QVector3D p, QVector3D n, QVector2D t) {
    o.v << p.x()<<p.y()<<p.z()<<n.x()<<n.y()<<n.z()<<t.x()<<t.y();
}
template<class F> void grid(Obj &o, int nu, int nv, bool smooth, F f) {
    for (int i=0;i<nu;i++) for (int j=0;j<nv;j++) {
        int c[6][2]={{0,0},{1,0},{1,1},{0,0},{1,1},{0,1}};
        QVector3D p[6]; QVector2D t[6];
        for (int k=0;k<6;k++) { t[k]={float(i+c[k][0])/nu, float(j+c[k][1])/nv}; p[k]=f(t[k].x(),t[k].y()); }
        for (int k=0;k<6;k+=3) {
            QVector3D n=QVector3D::normal(p[k],p[k+1],p[k+2]);
            for (int m=k;m<k+3;m++) vert(o,p[m],smooth?p[m].normalized():n,t[m]);
        }
    }
}
inline Obj primitive(int type) {
    Obj o; const float pi=float(M_PI);
    o.name = QStringList{"Cubo","Esfera","Cilindro","Plano","Cone","Rosca"}[type];
    if (type==0) for (int f=0;f<6;f++) {
        QQuaternion q = f<4 ? QQuaternion::fromAxisAndAngle(0,1,0,90*f)
                            : QQuaternion::fromAxisAndAngle(1,0,0,f==4?90:-90);
        grid(o,1,1,false,[&](float u,float v){ return q.rotatedVector({2*u-1,2*v-1,1}); });
    }
    if (type==1) grid(o,32,16,true,[&](float u,float v){
        float a=2*pi*u, b=pi*(v-.5f);
        return QVector3D(cos(b)*sin(a), sin(b), cos(b)*cos(a)); });
    if (type==2) grid(o,32,3,false,[&](float u,float v){
        int k=qRound(v*3); float r=(k==0||k==3)?0:1, a=2*pi*u;
        return QVector3D(r*sin(a), k<2?-1:1, r*cos(a)); });
    if (type==3) grid(o,1,1,false,[](float u,float v){ return QVector3D(4*u-2,0,2-4*v); });
    if (type==4) grid(o,32,2,false,[&](float u,float v){
        int k=qRound(v*2); float r=k==1?1:0, a=2*pi*u;
        return QVector3D(r*sin(a), k==2?1:-1, r*cos(a)); });
    if (type==5) grid(o,48,24,false,[&](float u,float v){
        float a=2*pi*u, b=2*pi*v, r=1+.35f*cos(b);
        return QVector3D(r*sin(a), .35f*sin(b), r*cos(a)); });
    return o;
}
inline QByteArray png(const QImage &i) {
    QByteArray a; QBuffer b(&a); b.open(QIODevice::WriteOnly); i.save(&b,"PNG"); return a;
}
inline bool writeFile(const QString &path, const QByteArray &d) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly|QIODevice::Truncate) && f.write(d)==d.size() && f.flush();
}
inline QByteArray projectData(const Scene &s) {
    auto vec=[](QVector3D v){ return QJsonArray{v.x(),v.y(),v.z()}; };
    QJsonArray objs, par;
    for (const Obj &o : s.objs)
        objs << QJsonObject{{"n",o.name},{"c",o.color.name()},{"p",vec(o.pos)},{"r",vec(o.rot)},{"s",vec(o.scl)},
            {"v",QString(QByteArray((const char*)o.v.data(),o.v.size()*4).toBase64())},
            {"t",o.tex.isNull()?QString():QString(png(o.tex).toBase64())}};
    for (float f : s.p) par << f;
    QJsonArray luz, cam;
    for (auto l : s.lights) luz << QJsonValue(vec(l));
    for (const Params &c : s.cams) { QJsonArray a; for (float f : c) a << f; cam << QJsonValue(a); }
    return QJsonDocument(QJsonObject{{"obj",objs},{"par",par},{"luz",luz},{"cam",cam}}).toJson();
}
inline bool saveProject(const Scene &s, const QString &path) { return writeFile(path,projectData(s)); }
inline bool loadProject(Scene &s, const QString &path) {
    QFile f(path); if (!f.open(QIODevice::ReadOnly)) return false;
    const QJsonObject root=QJsonDocument::fromJson(f.readAll()).object();
    if (!root["obj"].isArray() || root["par"].toArray().size()!=11) return false;
    auto vec=[](QJsonValue a){ return QVector3D(a[0].toDouble(),a[1].toDouble(),a[2].toDouble()); };
    Scene n;
    for (int i=0;i<11;i++) n.p[i]=root["par"][i].toDouble();
    for (auto x : root["obj"].toArray()) {
        QJsonObject j=x.toObject(); Obj o;
        o.name=j["n"].toString(); o.color=QColor(j["c"].toString());
        o.pos=vec(j["p"]); o.rot=vec(j["r"]); o.scl=vec(j["s"]);
        QByteArray d=QByteArray::fromBase64(j["v"].toString().toLatin1());
        if (d.size()%96) return false; // triângulos completos
        o.v.resize(d.size()/4); memcpy(o.v.data(),d.constData(),d.size());
        o.tex.loadFromData(QByteArray::fromBase64(j["t"].toString().toLatin1()));
        n.objs<<o;
    }
    if (root.contains("luz")) {
        n.lights.clear();
        for (auto l : root["luz"].toArray()) if (n.lights.size()<4) n.lights<<vec(l);
        if (n.lights.isEmpty()) return false;
    }
    for (const QJsonValue c : root["cam"].toArray()) {
        Params q=defaults; for (int i=0;i<11;i++) q[i]=c[i].toDouble(q[i]); n.cams<<q;
    }
    s=n; return true;
}
// Copia os arquivos escolhidos (inclusive URIs do Android) para uma pasta temporária.
inline bool importObj(Scene &s, const QStringList &files, QString &err) {
    QTemporaryDir dir; QString obj;
    for (const QString &f : files) {
        QString to=dir.filePath(QFileInfo(f).fileName());
        QFile in(f);
        if (!in.open(QIODevice::ReadOnly) || !writeFile(to,in.readAll())) { err="Não foi possível ler o arquivo escolhido."; return false; }
        if (to.endsWith(".obj",Qt::CaseInsensitive)) obj=to;
    }
    if (obj.isEmpty()) { err="Selecione um arquivo .obj (junto com o .mtl e as texturas)."; return false; }
    if (files.size()==1 && !files[0].startsWith("content:")) obj=files[0]; // desktop: vizinhos acessíveis
    Assimp::Importer imp;
    const aiScene *a=imp.ReadFile(QFile::encodeName(obj).constData(),
        aiProcess_Triangulate|aiProcess_GenSmoothNormals|aiProcess_PreTransformVertices|aiProcess_SortByPType);
    if (!a) { err=imp.GetErrorString(); return false; }
    for (unsigned i=0;i<a->mNumMeshes;i++) {
        const aiMesh *m=a->mMeshes[i]; Obj o; o.name=m->mName.C_Str();
        for (unsigned f=0;f<m->mNumFaces;f++) {
            if (m->mFaces[f].mNumIndices!=3) continue;
            for (int k=0;k<3;k++) {
                unsigned x=m->mFaces[f].mIndices[k];
                auto p=m->mVertices[x], n=m->mNormals[x];
                auto t=m->mTextureCoords[0]?m->mTextureCoords[0][x]:aiVector3D();
                vert(o,{p.x,p.y,p.z},{n.x,n.y,n.z},{t.x,t.y});
            }
        }
        const aiMaterial *mat=a->mMaterials[m->mMaterialIndex];
        aiColor3D c(.7f,.7f,.7f); mat->Get(AI_MATKEY_COLOR_DIFFUSE,c);
        o.color=QColor::fromRgbF(qBound(0.f,c.r,1.f),qBound(0.f,c.g,1.f),qBound(0.f,c.b,1.f));
        aiString t;
        if (mat->GetTexture(aiTextureType_DIFFUSE,0,&t)==AI_SUCCESS) {
            QString n=QString::fromUtf8(t.C_Str()).replace('\\','/');
            QDir base=QFileInfo(obj).dir();
            if (!o.tex.load(base.filePath(n))) o.tex.load(base.filePath(QFileInfo(n).fileName()));
        }
        if (!o.v.isEmpty()) s.objs<<o;
    }
    return true;
}
// Exporta com o Assimp para "dir": OBJ, MTL e texturas, já com as transformações.
inline bool exportScene(const Scene &s, const QString &dir, const QString &base) {
    const unsigned count=s.objs.size(); if (!count) return false;
    aiScene sc; sc.mRootNode=new aiNode("raiz");
    sc.mNumMeshes=sc.mNumMaterials=sc.mRootNode->mNumChildren=count;
    sc.mMeshes=new aiMesh*[count]; sc.mMaterials=new aiMaterial*[count]; sc.mRootNode->mChildren=new aiNode*[count];
    for (unsigned k=0;k<count;k++) {
        const Obj &o=s.objs[k]; const unsigned nv=o.v.size()/8;
        QMatrix4x4 M=o.matrix(); QMatrix3x3 N=M.normalMatrix();
        aiMesh *m=sc.mMeshes[k]=new aiMesh;
        m->mName=aiString("objeto"+std::to_string(k));
        m->mPrimitiveTypes=aiPrimitiveType_TRIANGLE; m->mMaterialIndex=k;
        m->mNumVertices=nv; m->mNumFaces=nv/3; m->mNumUVComponents[0]=2;
        m->mVertices=new aiVector3D[nv]; m->mNormals=new aiVector3D[nv];
        m->mTextureCoords[0]=new aiVector3D[nv]; m->mFaces=new aiFace[nv/3];
        for (unsigned i=0;i<nv;i++) {
            const float *v=o.v.constData()+i*8;
            QVector3D p=M.map(QVector3D(v[0],v[1],v[2])), q;
            for (int r=0;r<3;r++) q[r]=N(r,0)*v[3]+N(r,1)*v[4]+N(r,2)*v[5];
            q.normalize();
            m->mVertices[i]={p.x(),p.y(),p.z()}; m->mNormals[i]={q.x(),q.y(),q.z()};
            m->mTextureCoords[0][i]={v[6],v[7],0};
        }
        for (unsigned f=0;f<nv/3;f++) {
            m->mFaces[f].mNumIndices=3;
            m->mFaces[f].mIndices=new unsigned[3]{f*3,f*3+1,f*3+2};
        }
        aiMaterial *mat=sc.mMaterials[k]=new aiMaterial;
        aiString name("material"+std::to_string(k)); mat->AddProperty(&name,AI_MATKEY_NAME);
        aiColor3D c(o.color.redF(),o.color.greenF(),o.color.blueF()); mat->AddProperty(&c,1,AI_MATKEY_COLOR_DIFFUSE);
        if (!o.tex.isNull()) {
            QString file=base+QString("_%1.png").arg(k);
            if (!writeFile(dir+"/"+file,png(o.tex))) return false;
            aiString t(file.toStdString()); mat->AddProperty(&t,AI_MATKEY_TEXTURE_DIFFUSE(0));
        }
        aiNode *node=sc.mRootNode->mChildren[k]=new aiNode("objeto"+std::to_string(k));
        node->mParent=sc.mRootNode; node->mNumMeshes=1; node->mMeshes=new unsigned[1]{k};
    }
    Assimp::Exporter ex;
    return ex.Export(&sc,"obj",QFile::encodeName(dir+"/"+base+".obj").constData())==aiReturn_SUCCESS;
}
