#pragma once
#include <QComboBox>

// A desktop drop-down, never the menu-style popup aligned on the selected item.
class DropDownComboBox : public QComboBox {
public:
    explicit DropDownComboBox(QWidget* parent=nullptr);
    void showPopup() override;
};
