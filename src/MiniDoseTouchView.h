#pragma once
// Fills the reminder of medicines on the square glass (MiniSquareDoses.h)
// with data and words, and saves what the finger has answered
// (MiniDoseTouch.h). Included by MiniMode.cpp only, after MiniGlassMenuView.h.
#include "MiniSquareDoses.h"

namespace {
uspmini::SquareDoses s_doses;

/** Find the dose of a row in the list. False when it is gone. */
bool findDose(const char* list,const uspmini::DoseNotes& notes,const uspmini::DoseTouch::Row& row,
              uspmini::DoseRow& out) {
  uspmini::DoseWalk walk(list,notes,uint32_t(time(nullptr)));
  while(walk.next(out.dose)) {
    if(out.dose.plan!=row.plan||out.dose.med!=row.med)continue;
    out.line=walk.medicine().text;
    out.nameBytes=walk.medicine().nameBytes;
    out.textBytes=walk.medicine().textBytes;
    return true;
  }
  return false;
}

/** "прийнято", "пропущено" and so on. */
const char* doseAnswerWord(Language lang,uspmini::DoseState answer) {
  using uspmini::DoseState;
  if(answer==DoseState::Taken)return pick(lang,"прийнято","принято","taken");
  if(answer==DoseState::Skipped)return pick(lang,"пропущено","пропущено","skipped");
  if(answer==DoseState::Later)return pick(lang,"через 30 хв","через 30 мин","in 30 min");
  return pick(lang,"без відповіді","без ответа","no answer");
}

/** The line under the name: the dose, or the answer and how to take it back. */
void doseNote(Language lang,const uspmini::DoseTouch::Row& touch,const uspmini::DoseRow& dose,bool hidden,
              uspmini::SquareDoses::Row& row) {
  using Step=uspmini::DoseTouch::Step;
  if(row.failed)
    menuText(row.note,pick(lang,"не збережено, пробую ще раз","не сохранено, пробую ещё раз","not saved, trying again"));
  else if(touch.step==Step::Open) {
    if(!hidden&&dose.textBytes>dose.nameBytes)
      snprintf(row.note,sizeof(row.note),"%.*s",dose.textBytes-dose.nameBytes-1,dose.line+dose.nameBytes+1);
  } else snprintf(row.note,sizeof(row.note),"%s%s",doseAnswerWord(lang,touch.answer),touch.step==Step::Saved?"":
                  pick(lang," · торкніться, щоб скасувати"," · коснитесь, чтобы отменить"," · tap to undo"));
}

void fillDose(Language lang,const uspmini::DoseTouch& page,int i,const uspmini::DoseRow& dose,bool hidden) {
  using namespace uspmini;
  const DoseTouch::Row& touch=page.row(i);
  SquareDoses::Row& row=s_doses.rows[i];
  row.answered=touch.step!=DoseTouch::Step::Open;
  row.taken=row.answered&&touch.answer==DoseState::Taken;
  row.failed=page.failed()&&touch.step==DoseTouch::Step::Chosen;
  if(hidden)snprintf(row.name,sizeof(row.name),"%s %d",pick(lang,"Ліки","Лекарство","Medicine"),i+1);
  else snprintf(row.name,sizeof(row.name),"%.*s",int(dose.nameBytes),dose.line);
  const unsigned minute=unsigned(touch.plan%1440);
  snprintf(row.at,sizeof(row.at),"%02u:%02u",minute/60%24,minute%60);
  doseNote(lang,touch,dose,hidden,row);
}

void fillDoseWords(const MiniMode::View& v,int more) {
  char now[6];
  squareTime(v,now);
  if(more>0)snprintf(s_doses.time,sizeof(s_doses.time),"+%d · %s",more,now);
  else menuText(s_doses.time,now);
  menuText(s_doses.title,pick(v.lang,"Час приймати ліки","Приём лекарств","Time for medicine"));
  menuText(s_doses.later,pick(v.lang,"Через 30 хв","Через 30 мин","In 30 min"));
  menuText(s_doses.skip,pick(v.lang,"Пропустити","Пропустить","Skip"));
}
} // namespace

/** True while the reminder is on the glass and can take a tap. */
bool MiniMode::dosesOnGlass(const View& v) const {
  return notice_&&noticeMeds_&&dosesDrawn_&&!v.alarm&&!v.test;
}

/** A tap on the reminder. It stays for a minute after the last one. */
void MiniMode::tapDoses(int x,int y) {
  if(!doseTouch_.tap(x,y,millis()))return;
  noticeMs_=uint32_t(millis()-noticeAt_)+uspmini::kMedShownSec*1000u;
  noticeDrawn_=false;
}

/** The history or the list is another one: no touch of before counts. The
 *  reminder ends; it comes again within ten seconds when a dose is due. */
void MiniMode::forgetDoses() {
  doseTouch_.clear();
  if(notice_&&noticeMeds_)noticeMs_=0;
  dosesShownAt_=0;
}

/** Save one answer that can no longer be taken back. It waits for a moment
 *  when the write surely ends before the next alert check. */
void MiniMode::saveTouchedDose(const ClockSettings& clock) {
  using namespace uspmini;
  if(dosesTouchList_!=clock.miniMedsList) {   // another list: other numbers
    dosesTouchList_=clock.miniMedsList;
    forgetDoses();
  }
  const DoseTouch::Row* row=doseTouch_.toSave(millis());
  if(!row||!miniClient.lanStepFits(kMedWriteMs))return;
  const DoseNotes* notes=doseNotes(clock);
  if(!notes)return;
  int code=404;   // the dose is gone
  DoseRow dose;
  if(findDose(clock.miniMeds.c_str(),*notes,*row,dose)) {
    char name[kMedTextBytes+1];
    snprintf(name,sizeof(name),"%.*s",int(dose.nameBytes),dose.line);
    code=answerDose(clock,row->plan,name,row->answer);
  }
  if(code==503)doseTouch_.saveFailed(millis());
  else if(code!=200)doseTouch_.answered(row->plan,row->med,DoseState::Missed);
  noticeDrawn_=false;
}

/** Choose the doses of the page and write down what it shows. */
void MiniMode::fillDoses(const View& v) {
  using namespace uspmini;
  const char* list=v.clock->miniMeds.c_str();
  DoseRow rows[kDoseRows];
  const int due=doseRows(list,*doses_,uint32_t(time(nullptr)),true,rows);
  if(doseTouch_.done())doseTouch_.show(rows,due);
  s_doses={};
  s_doses.count=doseTouch_.count();
  int here=0;   // doses of this page that are due, as long as they are not saved
  for(int i=0;i<s_doses.count;++i) {
    DoseRow dose;
    if(!findDose(list,*doses_,doseTouch_.row(i),dose))dose.dose.state=DoseState::Missed;
    doseTouch_.known(i,dose.dose.state);
    here+=dose.dose.state==DoseState::Due;
    fillDose(v.lang,doseTouch_,i,dose,v.clock->miniMedsPrivate);
  }
  fillDoseWords(v,due-here);
  if(!s_doses.count)noticeMs_=0;   // nothing is left to remind of
}

/** The reminder with boxes to tick. False: no memory for the picture. */
bool MiniMode::drawDoses(const View& v) {
  if(!s_canvas.begin())return false;
  if(dosesDrawn_&&noticeDrawn_&&!uspmini::squareMoveDue())return true;
  if(!dosesDrawn_)s_canvas.forget();
  fillDoses(v);
  uspmini::drawSquareDoses(s_canvas,roundLook(v,duration_.seconds()),s_doses);
  showCanvas();
  dosesDrawn_=true;
  return true;
}
