#include "FrontPanel.h"
#include <cmath>
namespace {
constexpr int controlsX=722,columnPitch=66,topRow=36,bottomRow=88;
constexpr int brandingX=33,modelX=159,descriptorX=257;
constexpr int phonesX=127,volumeX=251,leftControlsY=93,lcdX=375,lcdY=28;
constexpr int screwInset=14;
constexpr int cardsX=964,cardWidth=157,cardPitch=177;
constexpr int midiLabelX=1340,midiLabelWidth=80;
const juce::Colour legends(0xffbac6c9),cyan(0xff55b9e9);
void gradient(juce::Graphics& g,juce::Rectangle<float> r,juce::Colour a,juce::Colour b,float radius) {
    g.setGradientFill(juce::ColourGradient(a,r.getX(),r.getY(),b,r.getX(),r.getBottom(),false));
    g.fillRoundedRectangle(r,radius);
}
void label(juce::Graphics& g,const juce::String& text,int x,int y,int width,int height,float size,bool centre=false) {
    g.setColour(legends);g.setFont(juce::FontOptions(size));
    g.drawText(text,x,y,width,height,centre?juce::Justification::centred:juce::Justification::centredLeft);
}
void screw(juce::Graphics& g,float x,float y) {
    g.setColour(juce::Colour(0xff090f13));g.fillEllipse(x-5,y-5,10,10);
    g.setColour(legends);g.drawLine(x-2,y,x+2,y,0.8f);
}
}
U110FrontPanel::Volume::Volume() {
    setComponentID("panel.volume");setName("Master volume");
    setSliderStyle(juce::Slider::RotaryVerticalDrag);setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);
    setRange(0,1);setValue(0.75,juce::dontSendNotification);
    setTooltip("Master output volume");
}
void U110FrontPanel::Volume::paint(juce::Graphics& g) {
    const auto centre=getLocalBounds().toFloat().getCentre();
    g.setColour(legends.withAlpha(.64f));
    for (int tick=0;tick<=10;++tick) {
        const auto angle=float(tick*27-135)*juce::MathConstants<float>::pi/180.f;
        const juce::Point<float> direction{std::sin(angle),-std::cos(angle)};
        g.drawLine({centre+direction*26.f,centre+direction*30.f},1.f);
    }
    g.setColour(juce::Colour(0xff080d10));g.fillEllipse(centre.x-23,centre.y-22,46,46);
    gradient(g,{centre.x-20,centre.y-21,40,40},juce::Colour(0xff454f54),juce::Colour(0xff121c22),20);
    g.setColour(juce::Colour(0xff66757c));g.drawEllipse(centre.x-20,centre.y-21,40,40,0.8f);
    const auto angle=float((getValue()*270.0-135.0)*juce::MathConstants<double>::pi/180.0);
    g.setColour(legends);g.drawLine(centre.x+std::sin(angle)*11,centre.y-std::cos(angle)*11,
                                  centre.x+std::sin(angle)*18,centre.y-std::cos(angle)*18,2);
}
void U110FrontPanel::Cap::cancelGesture() {
    gesture=Gesture::none;
    if(isDown()) setState(buttonNormal);
}
void U110FrontPanel::Cap::mouseDown(const juce::MouseEvent& event) {
    if(!isEnabled() || !event.mods.isLeftButtonDown()) return;
    const int source=event.source.getIndex();
    if(beforePress) beforePress(source);
    pointer=source;
    gesture=onHoldChanged && event.mods.isCommandDown() ? Gesture::command : Gesture::press;
    if(gesture==Gesture::press) setState(buttonDown);
}
void U110FrontPanel::Cap::mouseUp(const juce::MouseEvent& event) {
    if(!activeFor(event.source.getIndex())) return;
    const auto released=std::exchange(gesture,Gesture::none);
    const bool inside=getLocalBounds().contains(event.getPosition());
    if(released==Gesture::command) {
        if(isEnabled() && inside) {
            setHeld(!latched);
            onHoldChanged();
        }
        return;
    }
    setState(inside ? buttonOver : buttonNormal);
    if(onMouseReleased) onMouseReleased();
}
void U110FrontPanel::Cap::mouseEnter(const juce::MouseEvent& event) {
    if(gesture==Gesture::none) TextButton::mouseEnter(event);
}
void U110FrontPanel::Cap::mouseExit(const juce::MouseEvent& event) {
    if(gesture==Gesture::none) TextButton::mouseExit(event);
}
void U110FrontPanel::Cap::paintButton(juce::Graphics& g,bool over,bool down) {
    const auto face=getLocalBounds().toFloat().translated(0,down || latched?1.f:0.f);
    gradient(g,face,juce::Colour(over && isEnabled()?0xff505a5e:0xff41484c),juce::Colour(0xff1e2428),2);
    if(latched){g.setColour(cyan);g.drawRoundedRectangle(face.reduced(1),2,1);}
    if(getComponentID()=="panel.part" || getComponentID()=="panel.edit"){
        const juce::Rectangle<float> lens(face.getCentreX()-3,face.getY()+5,6,3);
        g.setColour(juce::Colour(0xff030708));g.fillRoundedRectangle(lens.expanded(.6f),1.5f);
        if(lit){g.setColour(juce::Colour(0xffff493c).withAlpha(.18f));g.fillRoundedRectangle(lens.expanded(3),3);}
        g.setColour(juce::Colour(lit?0xffff493c:0xff151b1d));g.fillRoundedRectangle(lens,1);
    }
}
void U110FrontPanel::CardSlot::paint(juce::Graphics& g) {
    const auto r=getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(juce::Colour(0xff070c10));g.fillRoundedRectangle(r,2);
    g.setColour(juce::Colour(0xff59676e));g.drawRoundedRectangle(r,2,0.8f);
    if(insertedNumber.isNotEmpty()) {
        const auto card=r.reduced(5.f,3.f);
        gradient(g,card,juce::Colour(0xff596c75),juce::Colour(0xff34464e),2);
        g.setColour(cyan);
        g.fillRoundedRectangle(card.withWidth(3.f),1);
        g.setColour(juce::Colours::whitesmoke);
        g.setFont(juce::FontOptions(10.f));
        g.drawText(insertedNumber,card.toNearestInt(),juce::Justification::centred);
    }
}
void U110FrontPanel::CardSlot::mouseDown(const juce::MouseEvent& event) {
    if(event.mods.isPopupMenu() && onMenu)onMenu();
}
void U110FrontPanel::bindCardMenus(std::function<void(unsigned,juce::Component&)> openMenu) {
    for(unsigned slot=0;slot<cards.size();++slot)
        cards[slot].onMenu=[this,slot,openMenu]{openMenu(slot,cards[slot]);};
}
void U110FrontPanel::setCardNotice(const juce::String& notice) {
    if(cardNotice==notice)return;
    cardNotice=notice;
    repaint();
}
void U110FrontPanel::setCardSlot(unsigned slot,const juce::String& number,const juce::String& description) {
    auto& card=cards[slot];
    card.setTooltip(description);
    card.setName(description);
    if(card.insertedNumber==number)return;
    card.insertedNumber=number;
    card.repaint();
}
U110FrontPanel::U110FrontPanel() {
    setComponentID("frontPanel");setName("U-110 front panel");
    addAndMakeVisible(volume);volume.setBounds(volumeX-32,leftControlsY-32,64,64);
    constexpr const char* ids[]{"part","cursorLeft","cursorRight","edit","dec","inc"};
    constexpr const char* names[]{"Part / Jump","Cursor left","Cursor right","Edit / Exit","Dec / Cancel","Inc / Enter"};
    for (unsigned i=0;i<buttons.size();++i) {
        auto& b=buttons[i];b=std::make_unique<Cap>(names[i]);b->setComponentID(juce::String("panel.")+ids[i]);
        b->setName(names[i]);b->setTooltip("Load validated U-110 ROMs to use panel controls");b->setEnabled(false);
        b->setBounds(controlsX+int(i%3)*columnPitch,i<3?topRow:bottomRow,50,24);addAndMakeVisible(*b);
        b->beforePress=[this](int source) {
            // A second down from this pointer means its previous up was lost.
            // A completed Command-click has no active gesture and stays latched.
            for(auto& key:buttons) {
                if(!key->activeFor(source)) continue;
                const juce::ScopedValueSetter<bool> scope(cancelling,true);
                key->cancelGesture();
                releaseJumpHold();
            }
        };
        b->onStateChange=[this,i]{syncButton(i);};
        if(i==0)b->onHoldChanged=b->onStateChange;
        b->onMouseReleased=[this]{releaseJumpHold();};
    }
    constexpr const char* locations[]{"upperLeft","upperRight","lowerLeft","lowerRight"};
    for (unsigned i=0;i<cards.size();++i) {
        auto& slot=cards[i];slot.setComponentID(juce::String("panel.card.")+locations[i]);
        slot.setName("PCM card slot "+juce::String(i+1));
        slot.setBounds(cardsX+int(i%2)*cardPitch,(i<2?topRow:bottomRow),cardWidth,24);addAndMakeVisible(slot);
    }
}
U110FrontPanel::~U110FrontPanel() {cancelGestures();}
void U110FrontPanel::cancelGestures() {
    const juce::ScopedValueSetter<bool> scope(cancelling,true);
    releaseJumpHold();
    for(auto& key:buttons) key->cancelGesture();
}
void U110FrontPanel::syncButton(unsigned i) {
    static constexpr unsigned inputBits[]{0,2,3,1,4,5};
    const bool down=buttons[i]->isEnabled() && (buttons[i]->isDown() || buttons[i]->isHeld());
    if(down==physicalDown[i])return;
    physicalDown[i]=down;
    if(cancelling && !down && cancelCallback) cancelCallback(inputBits[i]);
    else if(buttonCallback) buttonCallback(inputBits[i],down);
}
void U110FrontPanel::releaseJumpHold() {
    auto& jump=*buttons.front();
    if(!jump.isHeld())return;
    jump.setHeld(false);
    syncButton(0);
}
void U110FrontPanel::bindVolume(std::atomic<float>& gain) {
    volume.setValue(gain.load(),juce::dontSendNotification);
    volume.onValueChange=[this,&gain]{gain.store(float(volume.getValue()));};
}
void U110FrontPanel::syncVolume(float gain) {if(!volume.isMouseButtonDown()) volume.setValue(gain,juce::dontSendNotification);}
void U110FrontPanel::update(std::shared_ptr<const u110::ProbeResult> next) {
    if (boot!=next) {boot=std::move(next);hasLive=false;updateLamps(boot?boot->leds:u110::PanelLeds{});repaint();}
}
void U110FrontPanel::bindButtons(std::function<void(unsigned,bool)> callback,
                                 std::function<void(unsigned)> cancel) {
    buttonCallback=std::move(callback);
    cancelCallback=std::move(cancel);
}
void U110FrontPanel::setPanelEnabled(bool enabled) {
    if(panelEnabled==enabled)return;
    panelEnabled=enabled;
    if(!enabled)cancelGestures();
    for(unsigned i=0;i<buttons.size();++i) {
        auto& button=*buttons[i];
        button.setEnabled(enabled);
        button.setTooltip(enabled?(i==0?"Command-click to hold PART/JUMP, then click a Page Jump key.":button.getName()):"Load validated U-110 ROMs to use panel controls");
        syncButton(i);
    }
}
void U110FrontPanel::updateLamps(const u110::PanelLeds& leds){buttons[0]->setLamp(leds.partOn());buttons[3]->setLamp(leds.editOn());}
void U110FrontPanel::updateLive(const u110::PanelFrame& frame) {
    const auto& before=live.lcd;
    const auto& after=frame.lcd;
    const bool displayChanged=!hasLive || before.ddram!=after.ddram || before.ddramKnown!=after.ddramKnown ||
        before.cgram!=after.cgram || before.cgramKnown!=after.cgramKnown || before.twoLines!=after.twoLines ||
        before.shift!=after.shift || before.displayKnown!=after.displayKnown || before.displayEnabled!=after.displayEnabled;
    live=frame;hasLive=true;updateLamps(frame.leds);
    if(displayChanged)repaint();
}
void U110FrontPanel::setMidiActivity(const MidiActivityDisplay::Lights& next){if(midiLights.all!=next.all || midiLights.channels!=next.channels){midiLights=next;repaint();}}
void U110FrontPanel::paint(juce::Graphics& g) {
    gradient(g,getLocalBounds().toFloat().reduced(1),juce::Colour(0xff363e43),juce::Colour(0xff182229),5);
    for (int x:{screwInset,getWidth()-screwInset}) screw(g,float(x),float(getHeight())*0.5f);
    // The hardware's two-line legend extends above the left edge of the bezel.
    g.setColour(legends);g.setFont(juce::Font(juce::FontOptions(27)).withHorizontalScale(1.4f));
    g.drawText("Roland",brandingX,0,122,27,juce::Justification::centredLeft);
    g.setColour(cyan);g.setFont(juce::Font(juce::FontOptions(28,juce::Font::bold)).withHorizontalScale(1.1f));
    g.drawText("U-110",modelX,1,96,27,juce::Justification::centredLeft);
    g.setFont(juce::Font(juce::FontOptions(9)).withHorizontalScale(2.35f));
    g.drawText("PCM",descriptorX,2,80,12,juce::Justification::centredLeft);
    g.drawText("SOUND MODULE",descriptorX,13,190,12,juce::Justification::centredLeft);
    label(g,"PHONES",phonesX-35,48,70,16,10,true);label(g,"VOLUME",volumeX-38,48,76,16,10,true);
    label(g,"MIN",volumeX-43,119,30,14,8,true);label(g,"MAX",volumeX+13,119,30,14,8,true);
    g.setColour(juce::Colour(0xff10171b));g.fillEllipse(phonesX-18,leftControlsY-18,36,36);
    g.setColour(legends);g.fillEllipse(phonesX-14,leftControlsY-14,28,28);
    g.setColour(juce::Colours::black);g.fillEllipse(phonesX-10,leftControlsY-10,20,20);
    gradient(g,{lcdX,lcdY,310,98},juce::Colour(0xff121b21),juce::Colour(0xff4b595d),3);
    const auto* lcd=hasLive?&live.lcd:boot?&boot->lcd:nullptr;
    const bool display=lcd && lcd->displayKnown && lcd->displayEnabled;
    gradient(g,{lcdX+10,lcdY+11,290,76},juce::Colour(display?0xffb9cca0:0xff77866a),juce::Colour(display?0xff879b6c:0xff526044),2);
    auto rows=lcd?std::array<std::string,2>{lcd->row(0),midiActivityRow(*lcd,midiLights)}:std::array<std::string,2>{};
    if(cardNotice.isNotEmpty()) {
        rows[0]=cardNotice.toStdString();
        rows[0].resize(16,' ');
        rows[1].assign(16,' ');
    }
    for (unsigned row=0;row<2;++row) for (unsigned col=0;col<16;++col) {
        // All 16 firmware columns retain D20 metrics; trim one blank column's
        // width from each outer margin, not the firmware character content.
        // A 16-cell block occupies 15*14.9+15 by 35+31 logical pixels.
        const float x=lcdX+35.75f+float(col)*14.9f,y=lcdY+16.0f+float(row)*35.0f;
        g.setColour(juce::Colour(0xff182b14).withAlpha(0.045f));
        for(unsigned py=0;py<8;++py) for(unsigned px=0;px<5;++px) g.fillRect(x-1+float(px)*2.0f,y+float(py)*3.0f,1.5f,2.0f);
        if (!display) continue;
        const auto code=static_cast<unsigned char>(rows[row][col]);
        g.setColour(juce::Colour(0xff10230b).withAlpha(contrast));
        if (code<16) {
            for (unsigned py=0;py<8;++py) for (unsigned px=0;px<5;++px) {
                const auto index=(code&7u)*8+py;
                if(lcd->cgramKnown[index] && (lcd->cgram[index]&(1u<<(4-px))))
                    g.fillRect(x+float(px)*2.2f,y+4+float(py)*2.8f,1.8f,2.3f);
            }
        } else {
            g.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(),21,juce::Font::plain));
            g.drawText(juce::String::charToString(juce::juce_wchar(code)),int(x),int(y),15,31,juce::Justification::centredLeft);
        }
    }
    label(g,"PART",controlsX,topRow-20,50,16,8,true);
    label(g,"JUMP",controlsX,topRow+25,50,11,8,true);
    for (int col=0;col<3;++col) {
        constexpr const char* upper[]{"EDIT","DEC","INC"};
        constexpr const char* lower[]{"EXIT","CANCEL","ENTER"};
        label(g,upper[col],controlsX+col*columnPitch,bottomRow-20,50,16,8,true);
        label(g,lower[col],controlsX+col*columnPitch,bottomRow+28,50,13,8,true);
    }
    for (int i=0;i<2;++i) {
        const float x=float(controlsX+(i+1)*columnPitch+25),y=float(topRow-12);juce::Path arrow;
        if(i==0) {arrow.startNewSubPath(x+4,y-3);arrow.lineTo(x-4,y);arrow.lineTo(x+4,y+3);}
        else {arrow.startNewSubPath(x-4,y-3);arrow.lineTo(x+4,y);arrow.lineTo(x-4,y+3);}
        arrow.closeSubPath();g.setColour(legends);g.fillPath(arrow);
    }
    label(g,"PCM CARD",cardsX,15,cardWidth+cardPitch,18,10,true);
    label(g,"MIDI MESSAGE",midiLabelX,14,midiLabelWidth,22,8,true);
    g.setColour(juce::Colour(midiLights.all?0xff62ea54:0xff101a12));
    g.fillRect(midiLabelX+(midiLabelWidth-24)/2,42,24,5);
}
