#pragma once
#include <QtWidgets>

// Ícones de linha desenhados em código (sem arquivos externos).
inline QIcon icon(const QString &k) {
    QPixmap m(64,64); m.fill(Qt::transparent); QPainter p(&m);
    p.setRenderHint(QPainter::Antialiasing); p.scale(64./24,64./24);
    p.setPen(QPen(QColor("#e8eaf0"),1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    auto line=[&](double a,double b,double c,double d){ p.drawLine(QPointF(a,b),QPointF(c,d)); };
    if (k=="home") { p.drawPolyline(QPolygonF{{3,11},{12,4},{21,11}}); p.drawPolyline(QPolygonF{{6,10},{6,20},{18,20},{18,10}}); }
    else if (k=="save") { p.drawRoundedRect(QRectF(4,4,16,16),2,2); p.drawRect(QRectF(8,13,8,7)); line(8,4,8,8); }
    else if (k=="in"||k=="out") { line(12,3,12,14); if (k=="in") { line(7,10,12,15); line(17,10,12,15); } else { line(7,8,12,3); line(17,8,12,3); }
        p.drawPolyline(QPolygonF{{4,16},{4,20},{20,20},{20,16}}); }
    else if (k=="cube") { p.drawPolygon(QPolygonF{{12,3},{20,7},{20,17},{12,21},{4,17},{4,7}}); p.drawPolyline(QPolygonF{{4,7},{12,11},{20,7}}); line(12,11,12,21); }
    else if (k=="sphere") { p.drawEllipse(QRectF(3,3,18,18)); p.drawEllipse(QRectF(3,9,18,6)); }
    else if (k=="cyl") { p.drawEllipse(QRectF(5,3,14,6)); line(5,6,5,18); line(19,6,19,18); p.drawArc(QRectF(5,15,14,6),180*16,180*16); }
    else if (k=="plane") p.drawPolygon(QPolygonF{{8,8},{21,8},{16,17},{3,17}});
    else if (k=="cone") { line(12,3,5,18); line(12,3,19,18); p.drawEllipse(QRectF(5,15,14,6)); }
    else if (k=="torus") { p.drawEllipse(QRectF(2,6,20,12)); p.drawEllipse(QRectF(8,10,8,4)); }
    else if (k=="undo"||k=="redo") { if (k=="redo") { p.translate(24,0); p.scale(-1,1); }
        p.drawPolyline(QPolygonF{{9,5},{4,10},{9,15}}); p.drawPolyline(QPolygonF{{4,10},{16,10},{20,14},{20,19}}); }
    else if (k=="del") { line(4,7,20,7); line(9,4,15,4); p.drawPolyline(QPolygonF{{6,7},{7,20},{17,20},{18,7}}); }
    else if (k=="render") { p.drawRoundedRect(QRectF(3,7,18,13),2,2); p.drawEllipse(QPointF(12,13.5),3.5,3.5); line(8,4,16,4); }
    else if (k=="orbit") { p.drawEllipse(QPointF(12,12),3,3); p.drawArc(QRectF(3,6,18,12),30*16,300*16); }
    else if (k=="move") { line(12,3,12,21); line(3,12,21,12); for (int i=0;i<4;i++) { p.drawPolyline(QPolygonF{{9.5,5.5},{12,3},{14.5,5.5}}); p.translate(12,12); p.rotate(90); p.translate(-12,-12); } }
    else if (k=="rotate") { p.drawArc(QRectF(4,4,16,16),40*16,290*16); p.drawPolyline(QPolygonF{{14,7},{19,7},{19,2}}); }
    else if (k=="scale") { p.drawRect(QRectF(4,13,7,7)); line(11,13,20,4); p.drawPolyline(QPolygonF{{14,4},{20,4},{20,10}}); }
    else { line(12,5,12,19); line(5,12,19,12); }
    return QIcon(m);
}

inline void applyTheme(QApplication &app) {
    app.setStyle("Fusion");
    QPalette p(QColor("#242932"),QColor("#1b1e24"));
    for (auto r : {QPalette::WindowText,QPalette::Text,QPalette::ButtonText}) p.setColor(r,QColor("#e8eaf0"));
    p.setColor(QPalette::Base,QColor("#1b1e24")); p.setColor(QPalette::Highlight,QColor("#f2a93b"));
    p.setColor(QPalette::HighlightedText,QColor("#1b1e24"));
    app.setPalette(p);
    app.setStyleSheet(
        "QToolBar{background:#242932;border:0;padding:6px;spacing:4px}"
        "QToolButton{border:0;border-radius:8px;padding:6px 8px}"
        "QToolButton:hover{background:#2f3541}QToolButton:checked{background:#f2a93b33;border-bottom:2px solid #f2a93b}"
        "QPushButton{background:#2f3541;border:1px solid #404857;border-radius:8px;padding:9px 18px}"
        "QPushButton:hover{border-color:#f2a93b}QPushButton:disabled{color:#6d7482}"
        "QPushButton#primary{background:#f2a93b;color:#1b1e24;border:0;font-weight:600}"
        "QListWidget{border:1px solid #343b47;border-radius:10px;padding:4px;outline:0}"
        "QListWidget::item{padding:6px;border-radius:6px}QListWidget::item:selected{background:#f2a93b33;color:#e8eaf0}"
        "QLabel#title{font-size:28px;font-weight:700}QScrollArea{border:0}"
        "QSlider::groove:horizontal{height:4px;background:#404857;border-radius:2px}"
        "QSlider::sub-page:horizontal{background:#f2a93b;border-radius:2px}"
        "QSlider::handle:horizontal{background:#e8eaf0;width:18px;margin:-7px 0;border-radius:9px}");
}
