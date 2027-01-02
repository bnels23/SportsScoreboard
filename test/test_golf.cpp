// Build after PlatformIO installs ArduinoJson. Optional arguments replay saved ESPN boards.
#include <cassert>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#define ENABLE_SERIAL_STREAM 0
#include "EventStream.h"
#include "GolfFeed.h"
#include "GolfJson.h"
#include "DisplayRenderer.h"
#include "BroadcastSync.h"
#include "BroadcastJson.h"
#include "RotationEngine.h"
#include "ReleaseRules.h"

static std::vector<GameInfo> parse(std::istream& stream, bool valid = true) {
  struct Source { std::istream& in; int read() { return in.get(); } } input{stream};
  Golf::LeadersReader<Source> reader(input);
  JsonDocument filter, doc;
  Golf::buildFilter(filter.to<JsonObject>());
  std::vector<GameInfo> result;
  auto err = readBoardEvents(reader, doc, filter, [&](JsonVariantConst ev) {
    assert(ev["competitions"].size() <= 1);
    assert(ev["competitions"][0]["competitors"].size() <= 3);
    GameInfo game;
    if (Golf::parse(ev, game, Golf::localDay("2026-04-12"))) result.push_back(game);
  });
  assert(!err == valid);
  return result;
}
static std::string holes(int count) {
  std::string s = "[";
  for (int i = 0; i < count; ++i) {
    if (i) s += ",";
    s += "{\"period\":" + std::to_string((i+9)%18+1) + ",\"value\":4.0,\"scoreType\":{\"value\":1}}";
  }
  if (count < 18) s += R"(,{"value":0},{"value":null,"displayValue":"-1"})";
  return s + "]";
}

static std::vector<GameInfo> samples() {
  std::string board = R"({"leagues":[{"events":[]}],"events":[{"name":"Masters Tournament","id":"100",
    "date":"2026-04-09T04:00Z","endDate":"2026-04-12T04:00Z",
    "competitions":[{"competitors" : [
    {"athlete":{"shortName":"S. Scheffler"},"score":"-14","linescores":[
      {"period":3,"linescores":)" + holes(18) + R"(},{"period":4,"linescores":)" + holes(15) + R"(}]},
    {"athlete":{"shortName":"R. McIlroy"},"score":-13,"linescores":[{"period":4,"linescores":)" + holes(16) + R"(}]},
    {"athlete":{"displayName":"Viktor Hovland"},"score":{"displayValue":"-12"},"linescores":[{"period":4,"linescores":)" + holes(18) + "}]}";
  for (int i=0; i<155; ++i)
    board += R"(,{"athlete":{"shortName":"E. Test"},"score":"-6","unused":["} ] \" [",{}]})";
  board += R"(],"status":{"period":4,"type":{"name":"STATUS_IN_PROGRESS","state":"in"}}}]},
    {"id":"101","name":"RBC Heritage","competitions":[{"status":{"period":1,"type":{"state":"in"}},
    "competitors":[{"athlete":{"shortName":"E. van Rooyen"},"score":"E"},
    {"athlete":{"lastName":"H\u00f8jgaard"},"score":"+1"},
    {"athlete":{"lastName":"Out"},"score":"WD"}]}]},
    {"id":"102","name":"John Deere Classic","competitions":[{"status":{"period":3,"type":{"state":"in","name":"STATUS_DELAYED"}},
    "competitors":[{"team":{"displayName":"Novak/Griffin"},"score":"-2"}]}]},
    {"id":"103","name":"Ryder Cup","competitions":[{"status":{"type":{"state":"post"}},
    "competitors":[{"team":{"displayName":"USA"},"score":"13.5"},{"team":{"displayName":"EUR"},"score":"14.5"}]},
    {"id":"individual match","competitors":[{"athlete":{"lastName":"Excluded"},"score":"1"}]}]},
    {"id":"104","name":"The Open","date":"2026-04-13T04:00Z","competitions":[{"status":{"type":{"state":"pre"}}}]},
    {"id":"105","name":"Invalid","competitions":[{"status":{"type":{"state":"post"}}}]}]})";
  std::istringstream stream(board);
  return parse(stream);
}

static void testFeed(const std::vector<GameInfo>& games) {
  assert(games.size()==5);
  const auto& g = games[0];
  const auto& rows = g.golf.scores.rows;
  assert(g.league==L_PGA && strEq(g.key,"8:100") && g.state==GS_LIVE && g.period==4);
  assert(strEq(rows[0].name,"Scheffler") && rows[0].holes==15 && rows[0].score==-14);
  assert(strEq(rows[1].name,"McIlroy") && rows[1].holes==16 && rows[1].score==-13);
  assert(strEq(rows[2].name,"Hovland") && rows[2].holes==18 && rows[2].score==-12);
  const auto& f = games[1].golf.scores.rows;
  assert(strEq(f[0].name,"van Rooyen") && f[0].score==0 && f[0].holes==0);
  assert(strEq(f[1].name,"Hojgaard") && f[1].score==1 && !*f[2].name);
  assert(games[2].state==GS_BREAK && strEq(games[2].golf.scores.rows[0].name,"Novak/Griff"));
  assert(games[3].state==GS_FINAL && games[3].golf.matchPlay);
  assert(games[4].state==GS_PRE && strEq(games[4].statusText,"TOMORROW"));
  char json[511];
  JsonDocument doc;
  assert(writeGolfGame(g,"live",json,sizeof(json)) && !deserializeJson(doc,json));
  assert(doc["tier"]=="major" && doc["leaders"].size()==3 && doc["leaders"][2]["thru"]=="F");
  assert(doc["leaders"][1]["score"]=="-13" && doc["leaders"][0]["thru"]=="15");
  assert(writeGolfGame(games[1],"live",json,sizeof(json)) && !deserializeJson(doc,json));
  assert(doc["leaders"][0]["score"]=="E" && doc["leaders"][1]["score"]=="+1");
  assert(writeGolfGame(games[3],"final",json,sizeof(json)) && !deserializeJson(doc,json));
  assert(doc["leaders"][0]["score"]=="14.5" && doc["leaders"][0]["name"]=="EUR");
  assert(writeGolfGame(games[4],"pre",json,sizeof(json)) && !deserializeJson(doc,json));
  assert(doc["leaders"].size()==0 && !writeGolfGame(g,"live",json,20));
  std::istringstream empty(R"({"events":[]})"),broken(R"({"events":[{"competitors":[{},{},{},{"x":false})");
  assert(parse(empty).empty() && parse(broken,false).empty());
  std::istringstream playoff(R"({"events":[{"id":"200","name":"Arnold Palmer Invitational presented by Mastercard",
    "competitions":[{"status":{"period":5,"type":{"state":"in"}},"competitors":[
    {"athlete":{"lastName":"Kim"},"score":"-11","linescores":[
      {"period":4,"linescores":[{"value":4}]},{"period":5,"linescores":[{"value":3},{"value":0}]}]},
    {"athlete":{"lastName":"Lee"},"score":"-11","linescores":[{"period":5,"linescores":[]}]}
    ]}]}]})");
  const auto extra=parse(playoff);
  assert(extra.size()==1 && strEq(extra[0].statusText,"Playoff"));
  assert(strEq(extra[0].golf.tournament,"Arnold Palmer Invitational"));
  assert(extra[0].golf.scores.rows[0].holes==1 && extra[0].golf.scores.rows[1].holes==0);
  std::istringstream truncated(R"({"events":[{"competitions":[{"competitors":[{},{},{},{"id":"d"})");
  assert(parse(truncated,false).empty());
}

static void testRotation(const std::vector<GameInfo>& games) {
  Settings settings=defaultSettings();
  assert(!settings.leagueOn[L_PGA] && strEq(leagueInfo(L_PGA).key,"pga"));
  for (const char* s : {"Masters Tournament","PGA Championship","U.S. Open","The Open","The Open Championship"})
    assert(Golf::classify(s)==GolfTier::Major);
  for (const char* s : {"THE PLAYERS Championship","AT&T Pebble Beach Pro-Am","RBC Heritage",
       "The Genesis Invitational","Arnold Palmer Invitational pres. by Mastercard","the Memorial Tournament",
       "Cadillac Championship","Truist Championship","Travelers Championship",
       "FedEx St. Jude Championship","BMW Championship","TOUR Championship"})
    assert(Golf::classify(s)==GolfTier::Featured);
  for (const char* s : {"John Deere Classic","Genesis Scottish Open","Barracuda Championship","WM Phoenix Open"})
    assert(Golf::classify(s)==GolfTier::Regular);
  GameInfo major=games[0],featured=games[1],ordinary=games[2],team;
  ordinary.state=GS_LIVE;
  ordinary.priority=Golf::priority(ordinary);
  assert(major.priority>featured.priority && featured.priority>ordinary.priority);
  assert(major.isPrimetime && featured.isPrimetime && !ordinary.isPrimetime);
  team.state=GS_LIVE;
  copyStr(team.key,sizeof(team.key),"0:987");
  GameInfo out;
  uint32_t elapsed,dwell;
  auto slots=[&](std::vector<GameInfo> board){
    RotationEngine rotation;
    assert(rotation.current(board, 1000, 7000,out,elapsed,nullptr,false,&dwell));
    assert(rotation.cycle.size()==2);
    return std::make_pair(rotation.cycle[0].dwellMs,rotation.cycle[1].dwellMs);
  };
  auto m=slots({major,team}),big=slots({featured,team}),small=slots({ordinary,team});
  assert(m.first==28000 && big.first==21000 && m.second==7000 && big.second==7000);
  assert(small.first==small.second);
  auto split=slots({major,featured});
  assert(split.first>split.second);
  team.isFavorite=true;
  RotationEngine rotation;
  assert(rotation.current({major,featured,team}, 0,7000,out,elapsed));
  assert(rotation.cycle.size()==1 && out.isFavorite);
  GamePriority rules;
  rules.boost[L_PGA]=false;
  assert(Golf::priority(major,false)==ordinary.priority);
  assert(rotation.current({major,ordinary}, 1,7000,out,elapsed,nullptr,false,&dwell,nullptr,nullptr,false,0,false,rules));
  assert(rotation.cycle.size()==2 && dwell==21000 && rotation.cycle[0].dwellMs==rotation.cycle[1].dwellMs);
  assert(rotation.current({team,ordinary}, 1,7000,out,elapsed,nullptr,false,&dwell,ordinary.key));
  assert(strEq(out.key,ordinary.key));
  auto better=major;
  --better.golf.scores.rows[0].score;
  assert(!holdRegression(major,better));
  better.period=3;
  assert(holdRegression(major,better));
  auto finished=major;
  finished.state=GS_FINAL;
  assert(holdRegression(finished,major));
  finished.wentFinalMs=4000;
  const auto& upcoming=games[4];
  RotationEngine mixed;
  // Freshly finished major holds FINAL for FRESH_FINAL_HOLD_MS before yielding to live play.
  assert(mixed.current({finished,ordinary,upcoming},5000,10000,out,elapsed));
  assert(mixed.cycle.size()==1 && out.state==GS_FINAL && strEq(out.key,finished.key));
  assert(mixed.current({finished,ordinary,upcoming},5000+FRESH_FINAL_HOLD_MS,10000,out,elapsed));
  assert(mixed.cycle.size()==1 && strEq(out.key,ordinary.key));
  assert(mixed.current({finished,featured,upcoming},6000+FRESH_FINAL_HOLD_MS,10000,out,elapsed));
  assert(mixed.cycle.size()==1 && out.state==GS_LIVE && strEq(out.key,featured.key));
  auto delayed=major;
  delayed.state=GS_BREAK;
  assert(!holdRegression(delayed,major));
  assert(rotation.current({ordinary,delayed},6000,7000,out,elapsed));
  assert(rotation.cycle.size()==1 && strEq(out.key,ordinary.key));
  assert(rotation.current({team,delayed},7000,7000,out,elapsed));
  assert(rotation.cycle.size()==1 && out.isFavorite);
  // An overnight round break can share the idle schedule with a result
  // and the next start, without taking a team-game polling slot.
  finished.wentFinalMs=0;
  std::vector<GameInfo> overnight{delayed,finished,upcoming};
  assert(!applyLiveSlateFilter(overnight,8000) && overnight.size()==3);
  assert(loneIntermission(overnight)==-1);
  RotationEngine idle;
  assert(idle.current(overnight,8000,7000,out,elapsed));
  assert(idle.cycle.size()==3);
}

static void testSync(const std::vector<GameInfo>& samples) {
  BroadcastSettings s;
  JsonDocument rules;
  assert(!deserializeJson(rules,R"({"mode":"auto","seconds":0,"rules":[["*","pga",20]]})"));
  assert(readBroadcastSync(rules,s));
  BroadcastBuffer q;
  std::vector<GameInfo> board,feed{samples[0],samples[1]};
  q.publish(board,feed,s,1000);
  assert(board[0].syncing && !board[0].golf.scores.rows[0].name[0]);
  assert(q.latest(board[0],0).golf.scores.rows[0].score==-14);
  char json[511];
  assert(writeGolfGame(board[0],"live",json,sizeof(json)) && strstr(json,"\"leaders\":[]"));
  q.release(board,20999);
  assert(board[0].syncing);
  q.release(board,21000);
  assert(!board[0].syncing && board[0].golf.scores.rows[0].score==-14);
  std::swap(feed[0],feed[1]);
  auto& g=feed[1];
  g.observedMs=61000;
  auto& row=g.golf.scores.rows[0];
  row.score=-15;
  copyStr(row.name, sizeof(row.name), "Spieth");
  q.publish(board,feed,s,61000);
  assert(strEq(board[1].golf.scores.rows[0].name,"Scheffler"));
  assert(strEq(q.latest(board[1],1).golf.scores.rows[0].name,"Spieth"));
  std::swap(feed[0],feed[1]);
  q.publish(board,feed,s,62000);
  q.release(board,81000);
  assert(strEq(board[0].golf.scores.rows[0].name,"Spieth"));
  feed[0].observedMs=121000;
  feed[0].state=GS_FINAL;
  feed[0].golf.scores.rows[0].holes=18;
  q.publish(board,feed,s,121000);
  assert(board[0].state==GS_LIVE && board[0].finalPending);
  s.mode=SyncMode::Off;
  q.configure(board,s,122000);
  assert(board[0].state==GS_FINAL && board[0].golf.scores.rows[0].holes==18);
}

static void checkFrame(const GameInfo& g) {
  FrameBuffer fb;
  DisplayRenderer renderer(fb);
  renderer.drawGame(g,1000,500);
  assert(fb.px[1][2][0]==0xea && fb.px[7][1][2]==0x57);
  for (int y : {10,18,26}) {
    for(int x=36;x<38;x++)assert(fb.px[y][x][0]==0);
    assert(fb.px[y][48][0] || fb.px[y][47][0]);
  }
  // All three RGB565 frames checked pixel-for-pixel against the selected 2A mockup.
  uint8_t bytes[4096];
  auto checksum = [&] {
    fb.toRgb565(bytes);
    uint32_t hash = 2166136261u;
    for (uint8_t b : bytes) hash = (hash ^ b) * 16777619u;
    return hash;
  };
  assert(checksum() == 0xb6def70bu);
  if (const char* file=getenv("GOLF_FRAME")) {
    std::ofstream(file,std::ios::binary).write(reinterpret_cast<const char*>(bytes),sizeof(bytes));
    char json[511];
    assert(writeGolfGame(g,"live",json,sizeof(json)));
    std::ofstream(std::string(file)+".json") << json;
  }
  auto alt = g;
  alt.golf.scores = GolfScores{{{"Morikawa",-11,17},{"Finau",-11,18},{"Rose",-9,14}}};
  renderer.drawGame(alt,1000,500);
  assert(checksum() == 0xba98329fu);
  alt.golf.scores = GolfScores{{{"Fowler",-1,13},{"Spieth",0,18},{"Fleetwood",1,16}}};
  renderer.drawGame(alt,1000,500);
  assert(checksum() == 0x100e2c88u);
}

int main(int argc,char** argv) {
  auto games=samples();
  testFeed(games);
  testRotation(games);
  testSync(games);
  checkFrame(games[0]);
  printf("PGA parsing, display, API, broadcast delay and rotation passed. GameInfo %u bytes.\n",unsigned(sizeof(GameInfo)));
  for(int i=1;i<argc;++i) {
    std::ifstream f(argv[i],std::ios::binary);
    assert(f);
    for(const auto& g : parse(f)) {
      char json[511];
      assert(writeGolfGame(g,g.state==GS_FINAL?"final":"live",json,sizeof(json)));
      puts(json);
    }
  }
}
