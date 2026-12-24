#include "patrimoine.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>

namespace esphome::patrimoine {
using tessera::Font;
using tessera::Tone;
namespace ui = tessera::ui;

constexpr double MISSING = std::numeric_limits<double>::quiet_NaN();

static double number(JsonVariantConst v) {
  if (v.isNull()) return MISSING;
  if (v.is<const char *>()) {
    const char *s = v.as<const char *>();
    if (!s || !*s) return MISSING;
    char *end = nullptr;
    double d = std::strtod(s, &end);
    return end != s && *end == '\0' && std::isfinite(d) ? d : MISSING;
  }
  if (v.is<double>()) {
    double d = v.as<double>();
    return std::isfinite(d) ? d : MISSING;
  }
  return MISSING;
}

static double zero(double v) { return std::isfinite(v) ? v : 0.0; }
static std::string money(double v, bool cents=false) {
  if (!std::isfinite(v)) return "—";
  char buf[64];
  std::snprintf(buf, sizeof(buf), cents ? "%.2f" : "%.0f", std::fabs(v));
  std::string s(buf);
  auto dot = s.find('.');
  const size_t end = dot == std::string::npos ? s.size() : dot;
  std::string out = v < 0 ? "-" : "";
  for (size_t i=0; i<end; ++i) {
    if (i && (end-i)%3==0) out += " ";
    out += s[i];
  }
  if (dot != std::string::npos) { out += ","; out += s.substr(dot+1); }
  return out + " €";
}
static std::string percent(double v) {
  if (!std::isfinite(v)) return "—";
  char b[40]; std::snprintf(b,sizeof(b),"%.2f %%",v);
  std::string t(b); std::replace(t.begin(),t.end(),'.',','); return t;
}
static Tone tone(double v) {
  return !std::isfinite(v) || v==0 ? Tone::NORMAL : v>0 ? Tone::GOOD : Tone::ALERT;
}
static std::string signed_value(double v, bool pct, Font f) {
  if (!std::isfinite(v)) return "—";
  std::string text = pct ? percent(std::fabs(v)) : money(std::fabs(v));
  std::string sign = v>0 ? "+" : v<0 ? "-" : "";
  (void)f;
  return sign + text;
}
static lv_obj_t *label(lv_obj_t *p, Font f, theme::Role r, int x, int y, int w, int h,
                       lv_text_align_t align=LV_TEXT_ALIGN_LEFT) {
  auto *l=ui::label(p,f,r);
  lv_obj_set_pos(l,x,y); lv_obj_set_size(l,std::max(1,w),std::max(1,h));
  lv_obj_set_style_text_align(l,align,0);
  return l;
}
static void fit(lv_obj_t *l, const std::string &text, int w, int h) {
  Font face=Font::BODY;
  for (Font f:{Font::VALUE,Font::HEADLINE,Font::TITLE,Font::BODY_LARGE,Font::BODY}) {
    face=f;
    if (ui::text_width(text,f)<=w && ui::line_height(f)<=h) break;
  }
  ui::set_font(l,face);
  lv_obj_set_height(l,std::max(1,h));
  ui::set_text(l,text);
}
static void visible(lv_obj_t *o, bool on) {
  if(on) lv_obj_clear_flag(o,LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(o,LV_OBJ_FLAG_HIDDEN);
}

static void draw_arrow(lv_obj_t *o, std::array<lv_point_precise_t,5> &pts, double value,
                       int x, int y, int size, bool show) {
  const bool active=show && std::isfinite(value) && value!=0;
  visible(o,active);
  if(!active)return;
  int m=std::max(2,size/2);
  int tip=value>0?0:2*m, tail=value>0?2*m:0;
  pts[0].x=0;pts[0].y=m;
  pts[1].x=m;pts[1].y=tip;
  pts[2].x=2*m;pts[2].y=m;
  pts[3].x=m;pts[3].y=tip;
  pts[4].x=m;pts[4].y=tail;
  lv_line_set_points(o,pts.data(),5);
  lv_obj_set_pos(o,x,y);
  lv_obj_set_style_line_color(o,ui::tone_color(tone(value),theme::MUTED),0);
  lv_obj_invalidate(o);
}
static lv_obj_t *arrow_line(lv_obj_t *p) {
  auto *o=lv_line_create(p);
  lv_obj_clear_flag(o,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_line_width(o,std::max(1,ui::px(2)),0);
  return o;
}

struct Data {
  double total=MISSING,stocks=MISSING,cash=MISSING,scpi=MISSING,gold=MISSING,jewelry=MISSING;
  double change=MISSING,stock_change=MISSING,stock_pct=MISSING;
  uint32_t updated=0;
  std::array<double,90> all{}, month{};
  size_t na=0,nm=0;
  static size_t read_points(JsonVariantConst src, std::array<double,90> &out) {
    size_t i=0;
    for (JsonVariantConst v : src.as<JsonArrayConst>()) {
      if(i==out.size()) break;
      double d=number(v);
      if(std::isfinite(d)) out[i++]=d;
    }
    return i;
  }
  void read(JsonObjectConst d) {
    total=number(d["state"]);
    auto a=d["attributes"].as<JsonObjectConst>();
    stocks=number(a["stocks"]); cash=number(a["cash"]); scpi=number(a["scpi"]);
    gold=number(a["gold"]); jewelry=number(a["jewelry"]); change=number(a["change"]);
    stock_change=number(a["stock_change"]); stock_pct=number(a["stock_percent"]);
    const double t=number(a["updated"]);
    updated=std::isfinite(t)&&t>0&&t<4294967296.0 ? static_cast<uint32_t>(t):0;
    na=read_points(a["all_points"],all);
    nm=read_points(a["month_points"],month);
  }
  double residual() const {
    return std::isfinite(total)?total-zero(stocks)-zero(cash)-zero(scpi)-zero(gold)-zero(jewelry):MISSING;
  }
};

class SummaryTile : public tessera::Tile {
 public:
  explicit SummaryTile(const tessera::Plugin *p):p_(p){}
  void create(const tessera::TileContext &c) override {
    w_=c.width; h_=c.height; tile_=c.tile; entity_=c.entity?c.entity:"";
    hidden_=c.options["private_tile"] | false;
    const int th=ui::line_height(Font::BODY);
    vh_=std::max(th,std::min(ui::line_height(Font::VALUE)+ui::px(4),h_-2*th));
    title_=label(c.parent,Font::BODY,theme::MUTED,0,0,w_,th,LV_TEXT_ALIGN_CENTER);
    value_=label(c.parent,Font::VALUE,theme::INK,0,th,w_,vh_,LV_TEXT_ALIGN_CENTER);
    delta_y_=th+vh_; arrow_size_=std::max(4,th*2/3);
    delta_=label(c.parent,Font::BODY,theme::MUTED,arrow_size_+3,delta_y_,w_-arrow_size_-3,th,LV_TEXT_ALIGN_CENTER);
    arrow_=arrow_line(c.parent);
    delta_fits_=delta_y_+th<=h_; visible(delta_,delta_fits_);
    ui::set_text(title_,p_->text("title"));
    paint();
  }
  void on_state(JsonObjectConst d) override {
    total_=number(d["state"]);
    change_=number(d["attributes"]["change"]);
    paint();
  }
  void on_theme() override {paint();}
  void on_tap() override {
    tessera::open_card("patrimoine","detail",entity_,tile_,p_->text("detail"));
  }
 private:
  void paint() {
    if(!value_)return;
    ui::set_color(title_,theme::MUTED);ui::set_color(value_,theme::INK);
    const std::string s=hidden_ ? "••••" : money(total_);
    fit(value_,s,w_,vh_);
    ui::set_text(delta_,hidden_?p_->text("open"):signed_value(change_,false,Font::BODY));
    ui::set_tone(delta_, hidden_?Tone::NORMAL:tone(change_),theme::MUTED);
    draw_arrow(arrow_,arrow_pts_,change_,2,delta_y_+2,arrow_size_,!hidden_&&delta_fits_);
  }
  const tessera::Plugin *p_; int w_=0,h_=0,tile_=-1,vh_=0,delta_y_=0,arrow_size_=0; bool hidden_=false,delta_fits_=false;
  double total_=MISSING,change_=MISSING;
  std::string entity_;
  std::array<lv_point_precise_t,5> arrow_pts_{};
  lv_obj_t *title_{},*value_{},*delta_{},*arrow_{};
};

class DetailCard : public tessera::Card {
 public:
  explicit DetailCard(const tessera::Plugin *p):p_(p){}
  void open(const tessera::CardContext &c) override {
    w_=c.width; h_=c.height;
    const int body=ui::line_height(Font::BODY);
    const int title=ui::line_height(Font::TITLE);
    const int gap=std::max(2,ui::px(4));
    tab_h_=std::max(ui::mm(7),title);
    int a=w_*40/100,b=w_*33/100;
    tabs_[0]=label(c.parent,Font::BODY_LARGE,theme::INK,0,0,a,tab_h_,LV_TEXT_ALIGN_CENTER);
    tabs_[1]=label(c.parent,Font::BODY_LARGE,theme::INK,a,0,b,tab_h_,LV_TEXT_ALIGN_CENTER);
    tabs_[2]=label(c.parent,Font::BODY,theme::MUTED,a+b,0,w_-a-b,tab_h_,LV_TEXT_ALIGN_CENTER);
    int y=tab_h_+gap;
    hero_h_=std::min(ui::line_height(Font::VALUE)+gap,std::max(title,h_/7));
    hero_=label(c.parent,Font::VALUE,theme::INK,0,y,w_,hero_h_);
    y+=hero_h_;
    delta_y_=y; arrow_size_=std::max(5,body*2/3);
    change_=label(c.parent,Font::BODY_LARGE,theme::MUTED,arrow_size_+gap,y,w_-arrow_size_-gap,body+gap);
    arrow_=arrow_line(c.parent);
    y+=body+gap;
    change_note_=label(c.parent,Font::BODY,theme::MUTED,0,y,w_,body);
    y+=body+gap;
    chart_head_y_=y;
    chart_head_=label(c.parent,Font::TITLE,theme::INK,0,y,w_*72/100,title);
    period_=label(c.parent,Font::BODY,theme::ACCENT,w_*72/100,y,w_-w_*72/100,title,LV_TEXT_ALIGN_RIGHT);
    y+=title+gap;
    chart_y_=y;
    const int row_h=2*body+gap+ui::px(2);
    const int footer_h=body;
    const int desired=h_-y-3*row_h-footer_h-gap*2;
    compact_=desired<32;
    chart_h_=std::max(18,compact_?h_-y-footer_h-gap*2:desired);
    chart_w_=std::max(2,w_-4);
    graph_=lv_line_create(c.parent);
    lv_obj_set_pos(graph_,2,chart_y_);
    lv_obj_set_style_line_width(graph_,std::max(1,ui::px(2)),0);
    lv_obj_clear_flag(graph_,LV_OBJ_FLAG_CLICKABLE);
    empty_=label(c.parent,Font::BODY,theme::MUTED,0,chart_y_,w_,chart_h_,LV_TEXT_ALIGN_CENTER);
    y=chart_y_+chart_h_+gap;
    const int half=w_/2;
    for (size_t i=0;i<5;i++){
      const int x=(i%2)*half, yy=y+(i/2)*row_h;
      cat_name_[i]=label(c.parent,Font::BODY,theme::MUTED,x,yy,half-gap,body);
      cat_value_[i]=label(c.parent,Font::TITLE,theme::INK,x,yy+body,half-gap,body+gap);
    }
    footer_=label(c.parent,Font::BODY,theme::MUTED,0,std::max(0,h_-footer_h),w_,footer_h,LV_TEXT_ALIGN_RIGHT);
    const int by=chart_head_y_+gap;
    share_title_=label(c.parent,Font::BODY,theme::MUTED,0,by,w_,body);
    share_value_=label(c.parent,Font::HEADLINE,theme::INK,0,by+body,w_,ui::line_height(Font::HEADLINE)+gap);
    int ry=by+body+ui::line_height(Font::HEADLINE)+2*gap;
    rest_title_=label(c.parent,Font::BODY,theme::MUTED,0,ry,w_,body);
    rest_value_=label(c.parent,Font::HEADLINE,theme::INK,0,ry+body,w_,ui::line_height(Font::HEADLINE)+gap);
    int ny=ry+body+ui::line_height(Font::HEADLINE)+2*gap;
    stock_note_=label(c.parent,Font::BODY,theme::MUTED,0,ny,w_,body);
    paint();
  }
  void on_state(JsonObjectConst d) override {data_.read(d);paint();}
  void on_theme() override {paint();}
  void on_tick(uint32_t epoch) override {now_=epoch;paint_footer();}
  void on_tap() override {
    auto p=tessera::tap_point();
    if(p.x<0||p.y<0)return;
    if(p.y<tab_h_){
      if(p.x<w_*40/100)stocks_=false;
      else if(p.x<w_*73/100)stocks_=true;
      else hidden_=!hidden_;
      paint();
    }else if(!stocks_&&!hidden_&&p.y>=chart_head_y_&&p.y<chart_y_+chart_h_){
      month_=!month_;paint();
    }
  }
 private:
  void paint_graph() {
    const auto &v=month_?data_.month:data_.all;
    const size_t n=month_?data_.nm:data_.na;
    const bool ready=!hidden_&&std::isfinite(data_.total)&&n>=2;
    visible(graph_,ready);visible(empty_,!ready);
    if(!ready){ui::set_text(empty_,hidden_?p_->text("masked"):p_->text("no_history"));return;}
    auto bounds=std::minmax_element(v.begin(),v.begin()+n);
    const double low=*bounds.first, high=*bounds.second, span=high-low;
    for(size_t i=0;i<n;i++){
      points_[i].x=static_cast<int>(i*(chart_w_-1)/(n-1));
      double f=span>0?(v[i]-low)/span:0.5;
      points_[i].y=static_cast<int>((1-f)*(chart_h_-4))+2;
    }
    lv_line_set_points(graph_,points_.data(),static_cast<uint32_t>(n));
    lv_obj_set_pos(graph_,2,chart_y_);
    lv_obj_set_style_line_color(graph_,ui::tone_color(tone(v[n-1]-v[0]),theme::ACCENT),0);
    lv_obj_invalidate(graph_);
  }
  void paint_footer() {
    if(!footer_)return;
    std::string txt;
    if(!data_.updated)txt=p_->text("unknown");
    else if(now_>data_.updated&&now_-data_.updated>3600)txt=p_->text("stale");
    else{
      auto t=tessera::local_time(data_.updated);
      char b[12];std::snprintf(b,sizeof(b),"%02d:%02d",t.hour,t.minute);
      txt=std::string(p_->text("prices"))+" "+b;
    }
    ui::set_text(footer_,txt);ui::set_color(footer_,theme::MUTED);
  }
  void paint() {
    if(!hero_)return;
    ui::set_text(tabs_[0],p_->text("global"));ui::set_text(tabs_[1],p_->text("stocks"));
    ui::set_text(tabs_[2],p_->text(hidden_?"show":"hide"));
    ui::set_color(tabs_[0],stocks_?theme::MUTED:theme::ACCENT);
    ui::set_color(tabs_[1],stocks_?theme::ACCENT:theme::MUTED);
    ui::set_color(tabs_[2],theme::MUTED);
    const bool available=std::isfinite(data_.total);
    const double hero=stocks_?data_.stocks:data_.total;
    const double delta=stocks_?data_.stock_change:data_.change;
    fit(hero_,hidden_?"••••":!available?p_->text("unavailable"):money(hero,true),w_,hero_h_);
    ui::set_color(hero_,theme::INK);
    std::string diff=hidden_?"—":signed_value(delta,false,Font::BODY_LARGE);
    if(stocks_&&!hidden_&&std::isfinite(data_.stock_pct)) diff+="  ("+signed_value(data_.stock_pct,true,Font::BODY_LARGE)+")";
    ui::set_text(change_,diff);ui::set_tone(change_,hidden_?Tone::NORMAL:tone(delta),theme::MUTED);
    draw_arrow(arrow_,arrow_pts_,delta,0,delta_y_+2,arrow_size_,!hidden_&&available);
    ui::set_text(change_note_,p_->text(stocks_?"quotes":"last"));ui::set_color(change_note_,theme::MUTED);
    visible(chart_head_,!stocks_);visible(period_,!stocks_);
    if(!stocks_){
      ui::set_text(chart_head_,p_->text(month_?"history_month":"history_all"));
      ui::set_text(period_,p_->text("period"));paint_graph();
    }else{visible(graph_,false);visible(empty_,false);}
    const char *keys[]={"stocks","cash","scpi","gold","other"};
    const double amounts[]={data_.stocks,data_.cash,data_.scpi,zero(data_.gold)+zero(data_.jewelry),data_.residual()};
    for(size_t i=0;i<5;i++){
      const bool y=!stocks_&&!compact_;
      visible(cat_name_[i],y);visible(cat_value_[i],y);
      if(y){
        ui::set_text(cat_name_[i],p_->text(keys[i]));
        ui::set_text(cat_value_[i],hidden_?"••••":available?money(zero(amounts[i])):"—");
        ui::set_color(cat_name_[i],theme::MUTED);ui::set_color(cat_value_[i],theme::INK);
      }
    }
    visible(share_title_,stocks_);visible(share_value_,stocks_);
    visible(rest_title_,stocks_);visible(rest_value_,stocks_);visible(stock_note_,stocks_);
    if(stocks_){
      ui::set_text(share_title_,p_->text("share"));
      ui::set_text(share_value_,hidden_?"••••":available&&data_.total>0&&std::isfinite(data_.stocks)?percent(data_.stocks/data_.total*100):"—");
      ui::set_text(rest_title_,p_->text("rest"));
      ui::set_text(rest_value_,hidden_?"••••":available&&std::isfinite(data_.stocks)?money(data_.total-data_.stocks):"—");
      ui::set_text(stock_note_,p_->text("stocks_note"));
      ui::set_color(share_title_,theme::MUTED);ui::set_color(share_value_,theme::INK);
      ui::set_color(rest_title_,theme::MUTED);ui::set_color(rest_value_,theme::INK);ui::set_color(stock_note_,theme::MUTED);
    }
    paint_footer();
  }
  const tessera::Plugin *p_;
  Data data_;
  int w_=0,h_=0,tab_h_=0,hero_h_=0,chart_head_y_=0,chart_y_=0,chart_h_=0,chart_w_=0;
  bool stocks_=false,hidden_=false,month_=false,compact_=false;
  int delta_y_=0,arrow_size_=0;
  std::array<lv_point_precise_t,5> arrow_pts_{};
  uint32_t now_=0;
  std::array<lv_point_precise_t,90> points_{};
  lv_obj_t *tabs_[3]{},*hero_{},*change_{},*change_note_{},*chart_head_{},*period_{},*graph_{},*empty_{},*footer_{},*arrow_{};
  lv_obj_t *cat_name_[5]{},*cat_value_[5]{},*share_title_{},*share_value_{},*rest_title_{},*rest_value_{},*stock_note_{};
};

void Patrimoine::setup() {
  add_tile("summary",[this](){return new SummaryTile(this);});
  add_card("detail",[this](){return new DetailCard(this);},true);
}
} // namespace esphome::patrimoine
