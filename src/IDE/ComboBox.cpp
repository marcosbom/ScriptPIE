#include "ComboBox.h"
#include <QListView>
#include <QProxyStyle>
#include <QStyleFactory>
#include <QStyledItemDelegate>
#include <QScreen>
#include <algorithm>

namespace {
class ComboStyle:public QProxyStyle {
public:
    ComboStyle():QProxyStyle(QStyleFactory::create("Fusion")){}
    int styleHint(StyleHint hint,const QStyleOption* option=nullptr,const QWidget* widget=nullptr,QStyleHintReturn* data=nullptr)const override{
        if(hint==SH_ComboBox_Popup)return 0;
        if(hint==SH_ComboBox_PopupFrameStyle)return QFrame::NoFrame;
        return QProxyStyle::styleHint(hint,option,widget,data);
    }
};
class ComboDelegate:public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem& option,const QModelIndex& index)const override{auto result=QStyledItemDelegate::sizeHint(option,index);result.setHeight(std::max(27,result.height()));return result;}
};
}
DropDownComboBox::DropDownComboBox(QWidget* parent):QComboBox(parent){
    auto style=new ComboStyle;style->setParent(this);setStyle(style);
    auto list=new QListView;list->setObjectName("dropDownList");list->setFrameShape(QFrame::NoFrame);list->setContentsMargins(0,0,0,0);list->setSpacing(0);list->setUniformItemSizes(true);list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setStyleSheet("QListView{background:#202534;color:#eef0f6;border:0;margin:0;padding:0;outline:0;} QListView::item{border:0;margin:0;padding:4px 10px;} QListView::item:selected{background:#513969;color:#ffffff;}");
    setView(list);setItemDelegate(new ComboDelegate(this));setMaxVisibleItems(12);
}
void DropDownComboBox::showPopup(){
    QComboBox::showPopup();auto popup=view()->window();
    if(auto frame=qobject_cast<QFrame*>(popup))frame->setFrameShape(QFrame::NoFrame);
    popup->setContentsMargins(0,0,0,0);popup->setObjectName("comboPopup");popup->setStyleSheet("#comboPopup{background:#202534;border:1px solid #5a6279;margin:0;padding:0;}");
    auto origin=mapToGlobal(QPoint(0,height()));auto available=screen()->availableGeometry();int rows=std::min(count(),maxVisibleItems());int rowHeight=view()->sizeHintForRow(0);if(rowHeight<1)rowHeight=27;
    int desired=rows*rowHeight+2;int room=available.bottom()-origin.y()+1;
    popup->resize(width(),std::min(desired,std::max(1,room)));popup->move(origin);view()->scrollTo(model()->index(currentIndex(),modelColumn()),QAbstractItemView::EnsureVisible);
}
