# SPDX-License-Identifier: GPL-3.0-only
"""Companion for ViceWave. Receives display data only, never captures input."""
import re, os, sys, struct, ctypes as C, time, traceback
from pathlib import Path
BASE = Path(__file__).resolve().parent
LOG = Path(os.environ.get("LOCALAPPDATA",str(BASE))) / "ViceWave.log"
def log(line):
    try:
        with LOG.open("a", encoding="utf8") as out:
            out.write(time.strftime("%Y-%m-%d %H:%M:%S ") + str(line)+"\n")
    except OSError:
        pass

def samples(ms,offset=0):
    i=min(ms//3600,2)
    zh,en=[("各单位注意，目标正向海岸方向移动。","All units, subject moving toward the coast."),
           ("正在沿海岸搜索，请地面单位检查码头。","Searching the coast. Check the pier."),
           ("重新目视目标，路障已设置。","Visual regained. Roadblock in place.")][i]
    t=offset+i*3.6
    dep=[dict(unit="空中单位",stage="on_scene" if i else "en_route",label="空中单位已到场" if i else "空中单位在途", updatedAt=offset+(3.6 if i else 0))]
    if i:
        dep.append(dict(unit="路障",stage="on_scene" if i==2 else "requested", label="路障已设置" if i==2 else "路障待部署",updatedAt=t))
    status=dict(recognition=7 if i else 0,location=dict(place="大桥" if i==2 else "码头",updatedAt=t),deployments=dep)
    if i!=2: status["search"]=dict(state="active",updatedAt=t)
    if i: status["visual"]=dict(state="regained" if i==2 else "lost",updatedAt=t)
    if i:
        status.update(mobility=dict(description="青绿色四门轿车",mode="vehicle",updatedAt=t),
            suspects=dict(state="multiple",label="多名嫌犯",updatedAt=t),
            threat=dict(label="确认持械",certainty="confirmed",updatedAt=t),
            appearances=[dict(subjectId="suspect_a",description="年轻男性",updatedAt=t),
                         dict(subjectId="suspect_b",description="30多岁女性",updatedAt=t)],
            clothing=[dict(subjectId=k,parts=outfit(d,t)) for k,d in
                [("suspect_a","棒球帽 / 蓝色 · 夹克 / 工装裤"),("suspect_b","黄色 · 衬衫")]])
    calls=[]
    if ms<10600:
        for n,(role,z,e) in enumerate([("dispatcher" if i!=1 else "air_dispatch",zh,en),
              ("officer","巡逻车正在前往现场。","Patrol car en route."),
              ("military","基地各单位注意，暂停通行。","All base units, hold traffic.")][:1+i]):
            calls.append(dict(visible=True,provisional=False,stableText=z,text=z,sourceText=e,
                       speakerRole=role,audioId=str(100*offset+10*i+n+1),updatedAt=t-n*.2))
    return dict(status=status,caption=calls[0] if calls else None,captions=calls)

PAINT=dict(zip("黑 灰 白 银 蓝 绿 红 橙 黄 金 棕 米 粉 紫 深蓝 浅蓝 深灰 卡其".split(),
               "black grey white silver blue green red orange yellow gold brown beige pink purple navy sky charcoal khaki".split()))
PAINT.update(深蓝="dark blue",浅蓝="light blue",深灰="dark grey")
VEHICLE_COLORS=dict(PAINT,深银="dark silver",亮绿="bright green",深红="dark red",亮红="bright red",深橙="dark orange",亮橙="bright orange",亮黄="bright yellow",浅灰="light grey")
VEHICLE_PARTS=re.compile(r"^((?:[浅深亮]?[黑灰白银蓝绿红橙黄金棕米粉紫青褐]色|多色|深色|浅色))?((?:带品牌标识|鲜艳|有贴膜|定制改装|改装过|车身有凹痕|受损|底盘升高|冒烟|装甲|严重损坏|破旧|底盘降低|撞毁|重度改装|造型特殊|颜色鲜艳|新近款式)的)?([0-9]{2,4}年代款?的?)?(.+)$")
def vehicle_fact(value,now,previous):
    mode="foot" if "徒步" in value else "boat" if "船" in value else "aircraft" if "飞机" in value else "car"
    paint,style,era,model=VEHICLE_PARTS.fullmatch(value).groups("")
    if previous and mode==previous.get("mode")=="car" and 0<=now-previous["updatedAt"]<15:
        old=previous["description"]
        c,s,y,m=VEHICLE_PARTS.fullmatch(old).groups("")
        if value=="车辆" or (m=="皮卡" and value=="卡车"):
            return previous
        if m==model and not (c and paint and c!=paint) and not (y and era and y!=era):
            if not (paint or style or era) and old!=value:return previous
            paint=paint or c
            style=style or s
            era=era or y
    return dict(updatedAt=now,description=paint+style+era+model,mode=mode,colorKey=VEHICLE_COLORS.get(paint[:-1],""))

def garment_key(name):
    for key,pattern in (("headgear","帽|头盔|面罩|頭盔"),("fullBody","连衣裙|连体|連衣裙|連體|扮装服|套装|工作服"),("bottom","裤|裙|褲"),("top","衫|恤|夹克|夾克|上衣|上装|背心|外套|卫衣|毛衣|西装|大衣|衛衣|上裝|西裝|露脐装|胸罩|马甲|卫衣|吊带|上身|抹胸")):
        if re.search(pattern,name):return key
    return ""

def garment(name,now):
    hue=name.split("色",1)[0] if "色" in name else ""
    return dict(description=name,type=name,colorKey=PAINT.get(hue,""),updatedAt=now)

def outfit(value,now):
    return {garment_key(n):garment(n,now) for n in value.split(" / ") if garment_key(n)}

def merge_facts(entries,k,v,now):
    # Only combine explicit structured records within a single subject.
    if k=="C":
        clothes=entries.setdefault("clothes",{})
        other=[]
        for name in v.split(" / "):
            slot=garment_key(name)
            if not slot:
                other.append(name);continue
            if slot=="fullBody":
                clothes.pop("top",None);clothes.pop("bottom",None)
            elif slot in ("top","bottom"):clothes.pop("fullBody",None)
            clothes[slot]=garment(name,now)
        if other:entries["extra"]=(" / ".join(other),now)
    else:
        traits=entries.setdefault("traits",{})
        for text in re.split(r"[ ，,、/·]+",v):
            if not text:continue
            group=next((key for key,pat in (("hair","发$|髮$|光头|光頭"),("build","体型|體型|瘦|胖|健壮"),("height","身高|高个|矮个|英尺|公分|厘米"),("person","男性|女性|男子|女子|男人|女人")) if re.search(pat,text)),"detail:"+text)
            if group.startswith("detail:") and group not in traits:
                old=[g for g in traits if g.startswith("detail:")]
                if len(old)>=4:del traits[old[0]]
            traits[group]=text
        entries["A"]=(" · ".join(traits.values()),now)

# Native text IDs with no direct local alias. Title and artist only, never a lyric clock.
# Derived from radio_tracks.json (GPL-3.0), see RADIO-NOTICE.md.
def load_music(path):
    result={
        0x00339f40: ('Episode #048 - The Last Frontier', 'Vice City True Stories'),
        0x00ee4ea3: ('300 Blackout', 'Kodak Black'),
        0x013d0922: ('Candy', 'Rosalía'),
        0x020244c7: ('Mass in B Minor, BWV 232: Sanctus', 'Johann Sebastian Bach'),
        0x0211eae2: ('Pax', 'Dwnply'),
        0x0673ef22: ('Bohan Beach Killer', 'Fuck, Marry, Murder'),
        0x084871b4: ('Episode #406 - Stevie J', 'Drunk Kings'),
        0x089df7d7: ('Episode #404 - DWNPLY', 'Drunk Kings'),
        0x08e2afcd: ('Rebelión (No Le Pegue a la Negra)', 'Joe Arroyo y la Verdad'),
        0x0b56aaf7: ('Simulation (Mano Le Tough Remix)', 'Róisín Murphy'),
        0x0d18ec49: ('Fuck These Hoes', 'Real Dimez'),
        0x0e897399: ('Walk Softly On This Heart Of Mine', 'The Kentucky Headhunters'),
        0x11fb3b09: ('Les préludes, S. 97', 'Franz Liszt'),
        0x1327d4aa: ('Atmosphere Strut (Part 1 & 2)', 'Cloud One'),
        0x13ece34b: ('Fried (She a Vibe)', 'Future & Metro Boomin'),
        0x13f5a293: ('Flower In A Hurricane', 'Justice ft. Tame Impala, Sza, King Gizzard & the Lizard Wizard'),
        0x15836051: ('Thank You Deeply', 'Mystery Tiime'),
        0x16123c9f: ("Love From The Sun (Louie Vega's We Out Here Edit)", 'Elements of Life ft. Rahsaan Patterson & Cindy Mizelle'),
        0x163d21c6: ('Qué es lo que Haré Para Amarte', 'Luis Antonio Díaz y Su Sol Banda'),
        0x1882e3b3: ('Hard Out Here For A Pimp', 'Three 6 Mafia ft. Paula Campbell'),
        0x18c5fa84: ('Dance With Me', '112'),
        0x18faba54: ('If There Are Health Food Stores, Then What Is Everything Else?', 'Food Courts'),
        0x1af63ca0: ('Silk', 'Fuse One'),
        0x1d3d9026: ('WHATCHU KNO ABOUT ME', 'Glorilla ft. Sexyy Red'),
        0x1ede50af: ('AHH YEA', 'Playboi Carti'),
        0x207ca6a3: ('Crime Couples', 'Fuck, Marry, Murder'),
        0x221389c5: ('Ou Paka Fè Sa', 'DJ Platnum-D'),
        0x2297271c: ('Meltdown', 'Final Act'),
        0x238e173c: ('Solid', 'Ashford & Simpson'),
        0x24dfb381: ('Politik', 'Dwnply'),
        0x274a0211: ('Soak City (Do It)', '310babii, Blueface & Tyga ft. Ohgeesy & Bluebucksclan'),
        0x2816655f: ('Body Rock FM', 'Pawsa & Fast Eddie'),
        0x2be8e491: ("Buy U A Drank (Shawty Snappin')", 'T-Pain FT. YUNG JOC'),
        0x2cb8a440: ('Baby', 'Brandy'),
        0x2d329083: ('I Was In a Titty Bar', 'Final Act'),
        0x2d731ac0: ('Symphony No. 3 in F Major, Op. 90: III. Poco allegretto (Goodbye Again)', 'Johannes Brahms'),
        0x2d768db3: ('Si Es Trucho Es Trucho (Remix)', 'Axel Rulay ft. Farruko & el Alfa'),
        0x2f659357: ('She Make It Clap (Remix)', 'Soulja Boy ft. French Montana'),
        0x307b73e6: ('In The End', 'Linkin Park'),
        0x3083ca28: ("Hit 'Em Up Style (Oops!)", 'Blu Cantrell'),
        0x31387587: ('Against All Odds (Take A Look At Me Now)', 'Phil Collins'),
        0x316a03ca: ('Ola Afta Pou Fovamai', 'Alkistis Protopsalti'),
        0x341ef92b: ('Nothing But You (DJ Tennis Remix)', 'Bob Moses'),
        0x361079bd: ('Moral Tem Hora (Ray Mang Edit)', 'Cristina Camargo'),
        0x37318430: ('Trippy Yeah', 'Jimi Jules & Black Coffee'),
        0x38485e07: ('Episode #402 - Family', 'Drunk Kings'),
        0x384e78c7: ("Is There Any Way (You'd Stay Forever)", 'Jessi Colter'),
        0x396671d5: ('REBIRTH OF SLICK (COOL LIKE DAT)', 'Kassa Overall'),
        0x397e2a72: ('Juggling with Dog Turds', 'Final Act'),
        0x3a1e898e: ('SAMURAI (SAMBA HOUSE REMIX)', 'Jazztronik'),
        0x3c44bf65: ('Different Side', 'Michael Bibi & Kinahau ft. Audio Bullys'),
        0x3d14927b: ('Born N Raised', 'DJ Khaled ft. Trick Daddy, Rick Ross & Pitbull'),
        0x3d23fbfb: ("Fool (If You Think It's Over)", 'Chris Rea'),
        0x3dfa962e: ('If You Leave', 'Orchestral Manoeuvres in the Dark'),
        0x3e371cb0: ('She Blew My Mind (69 Times)', 'Rick James'),
        0x435929c0: ('Moral Tem Hora (Ray Mang Edit)', 'Cristina Camargo'),
        0x491b060d: ("Rockin' Into The Night", '38 Special'),
        0x4a080dee: ("But I Think It's A Dream", 'Captain & Tennille'),
        0x4bc63ad2: ('From London To Lagos (Bayaka Remix)', 'Eparapo ft. Dele Sosimi'),
        0x4c90d388: ('Illegal', 'Pinkpantheress'),
        0x4e4b8525: ('The First Time Ever I Saw Your Face', 'Roberta Flack'),
        0x4fc588d4: ('Russo Assassination', 'Fuck, Marry, Murder'),
        0x53376414: ('Sinfonia concertante for Violin and Viola in E-Flat Major, K. 364: II. Andante', 'Wolfgang Amadeus Mozart'),
        0x54b6cd7b: ('Skhaftin Saka Fonque / Star Chasers', 'Atmos Blaq / 4HERO'),
        0x59c9fc5f: ('Pick Up The Phone', 'Pawsa ft. Nate Dogg'),
        0x5a6dfb7d: ('Under Me Sleng Teng Version', 'King Jammy'),
        0x5b39806a: ('E Samba 2018', 'Junior Jack & Tube & Berger'),
        0x5bb35cb4: ('Glad to Know You (Todd Terje Re-Edit)', 'Chaz Jankel'),
        0x5bb96ac0: ('Symphony No. 5 in D Minor, Op. 47: IV. Allegro non troppo', 'Dmitri Shostakovich'),
        0x5d7300a1: ("Don't Play Around", 'Kettama & Chris Stassy'),
        0x5f9072e5: ('Side 2 Side', 'Three 6 Mafia'),
        0x614e570f: ('Whip.wav', 'Moses Yoofee Trio'),
        0x61be6a2a: ('Think Twice (4hero Remix)', "Gilles Peterson's Havana Cultura Band ft. Danay & Carina"),
        0x6557aa09: ('Midnight Sun (Girls Trip)', 'Zara Larsson & Pinkpantheress'),
        0x68909091: ('KAMIKAZI', "D'Angelo"),
        0x68feddf7: ('Thank You Deeply', 'Mystery Tiime'),
        0x6b070647: ('Nocturnes, L. 91: II. Fêtes', 'Claude Debussy'),
        0x6c3cfa8b: ('Run No More (A Vuo Mo)', 'Hugh Masekela'),
        0x6d8964ad: ('Ras Menilik Congo (Harp)', 'Augustus Pablo'),
        0x7243e182: ('Fastlove, Pt. 1', 'George Michael'),
        0x73536421: ('Macacoa 2000', 'Rauw Alejandro'),
        0x736ce89e: ('Unwritten', 'Natasha Bedingfield'),
        0x73d809f5: ('Slow Motion', 'Juvenile ft. Soulja Slim'),
        0x74aea4c0: ("We Don't Need Another Hero (Thunderdome)", 'Tina Turner'),
        0x74dd7b5d: ('Freak On A Leash', 'Korn'),
        0x75786173: ('Rebirth of Slick (Cool Like Dat)', 'Digable Planets'),
        0x76794a67: ("Thanks to the Cathouse (I'm in the Doghouse With You)", 'Waylon Jennings'),
        0x77788092: ('TF?', 'Don Toliver'),
        0x79939ee8: ('Crime Pays', 'Daryl Hall & John Oates'),
        0x7affc10a: ('Return To Bhibo', "Barry Can't Swim"),
        0x7b6bffbe: ('Se Me Nota (Agarrame)', 'Chimbala & Omega'),
        0x7d1dcd1c: ('All Night Long (All Night)', 'Lionel Richie'),
        0x7d1e3ec7: ('Brighter Days (Marco Lys Remix)', 'Cajmere ft. Dajae'),
        0x7d649003: ('Illegal', 'Pinkpantheress'),
        0x7e6c1635: ('Freak Me', 'Silk'),
        0x80be1042: ('Episode #022 - The Alchemist', 'The Safe Trap'),
        0x86372857: ('La valse, M. 72', 'Maurice Ravel'),
        0x87914f2d: ('Yumi', 'Notre Dame'),
        0x8821e491: ('Isaka (6am)', 'Ciza, Thukuthela & Jazzwrld'),
        0x8925aaa4: ('Piano Concerto No. 2 in G Minor, Op. 16: IV. Finale (Allegro tempestoso)', 'Sergei Prokofiev'),
        0x8d172ed2: ('My Computer', 'Adana Twins ft. Glowal'),
        0x8d5a2c9c: ('XTC', 'DJ Koze'),
        0x8f67d1ce: ('West Coast (Solomun Remix)', 'Lana del Rey'),
        0x94934b51: ('Episode #047 - Camila Fuentes', 'Vice City True Stories'),
        0x95efb026: ('T-Shirt', 'Migos'),
        0x9929531e: ('Rej', 'ÂME'),
        0x99daf2e3: ('CANDY', 'Mandy Moore'),
        0x9e087af3: ('Ye Ye', 'Daphni'),
        0x9f04f480: ('Baby (Tony Romera Remix)', 'Four Tet'),
        0xa1f3ad9d: ('Baby I Love Your Way / Freebird', 'Will to Power'),
        0xa3062e69: ('Blow My Mind (CA7RIEL & Paco Amoroso Version)', 'Robyn, Ca7riel & Paco Amoroso'),
        0xa3d124d7: ("Ain't It Time", 'Queen Yahna'),
        0xa4ae0cca: ('Damn', 'Dom Dolla & Solomun'),
        0xa4c68953: ('Forever More', 'Tom Browne'),
        0xa5b917c7: ('Forever More', 'Moloko'),
        0xa77c15d7: ('Gan Ai Gan Zuo', 'George Lam'),
        0xa9ebbc73: ('Cooties (Remix)', 'Real Dimez ft. Sexyy Red'),
        0xaae26e04: ('Lost Without You', 'Skream & Fletch'),
        0xac502816: ('Wishing (If I Had A Photograph Of You)', 'A Flock Of Seagulls'),
        0xad463b7c: ('Show Me Love', 'Robyn'),
        0xadaf7517: ('Symphony No. 6 in A Minor "Tragic": I. Allegro energico, ma non troppo. Heftig, aber markig', 'Gustav Mahler'),
        0xb00c4ef7: ("Stop Draggin' My Heart Around", 'Stevie Nicks ft. Tom Petty and the Heartbreakers'),
        0xb09ffc77: ('Personal', 'Jaden Thompson & Rampa ft. Nafe Smallz'),
        0xb1b39cf5: ('Bismuth', 'Renato Cohen'),
        0xb1e2c9e9: ('Eddie Low', 'Fuck, Marry, Murder'),
        0xb243f990: ("Still Ballin' (Nitty Remix)", '2PAC ft. Trick Daddy'),
        0xb4c82d1b: ("It Keeps You Runnin'", 'The Doobie Brothers'),
        0xb7248c72: ("What You Won't Do For Love", 'Bobby Caldwell'),
        0xb869f4f5: ('Damn It Feels Good to Be a Gangsta', 'Geto Boys'),
        0xbbf0eaea: ('Catch Up Witcha Kind', 'Denzel Curry'),
        0xbbfbe420: ('Episode #405 - Wax', 'Drunk Kings'),
        0xbcac0995: ('Episode #023 - Too Late Now', 'The Safe Trap'),
        0xbd16eb43: ("That's All Right", 'Jimmy Rogers'),
        0xbf6a373a: ('Simple Times', 'Sg Lewis & DJ Seinfeld'),
        0xbf9acf85: ('Feels so Good #1', 'Junior Kimbrough'),
        0xc06d978c: ('Seek & Destroy', 'Metallica'),
        0xc134b9dc: ('Jack & Diane', 'John Mellencamp'),
        0xc59415a4: ('Stone Kold Krazy Luuv', 'Jesse Johnson & Dām Funk'),
        0xc763cd8a: ('#1 Stunna', 'Big Tymers ft. Juvenile & Lil Wayne'),
        0xc82bc33e: ('Shake Dat Ass (Twerk Song)', 'Bossman Dlow'),
        0xc8aa15fe: ('Dance With Me', 'A Boogie Wit da Hoodie ft. Elkan'),
        0xcb2b4069: ('Baby', 'Prospa & Murda Beatz'),
        0xcde7cda3: ('Skhaftin Saka Fonque', 'Atmos Blaq'),
        0xce5f7325: ('6:45', 'Naïka'),
        0xcf4acf30: ("I'm N Luv (Wit A Stripper)", 'T-PAIN ft. Mike Jones'),
        0xd12feae1: ('The Captain Of Her Heart', 'Double'),
        0xd3556ff3: ("Ain't It Time", 'Queen Yahna'),
        0xd4e3a720: ('The Church (DJ Lag & Palms Trax Remix)', 'Rampa'),
        0xd9efe3c5: ('Messiah, HWV 56: Pt. III: Aria. I know That my Redeemer liveth (Soprano)', 'George Frideric Handel'),
        0xdb739aca: ('Fatal Incursion', 'Fuck, Marry, Murder'),
        0xdc1b415b: ('Episode #021 - Countdown to Lockdown', 'The Safe Trap'),
        0xdc658070: ('Armed', 'Pryda'),
        0xdd5fc371: ('Ies Manziel', 'Wim Damri'),
        0xdfb3d054: ('Tú Con Él', 'Frankie Ruiz'),
        0xe0834d1e: ('Symphony No. 5 in E-Flat major Op. 82: III. Allegro molto', 'Jean Sibelius'),
        0xe203b882: ("Money's Too Tight (To Mention)", 'Simply Red'),
        0xe41e6383: ('Chimicalissimo', 'Argoman'),
        0xe7f2feab: ('Symphony No. 5 in E Minor, Op. 64, TH 29: IV. Andante maestoso - Allegro vivace', "Pyotr Il'yich Tchaikovsky"),
        0xe8577992: ('Hammerhead', 'Flotsam & Jetsam'),
        0xeb891ba5: ('Sinfonietta, JW VI/18: V. Allegro', 'Leoš Janáček'),
        0xed923acf: ("When You're Hot, You're Hot", 'Jerry Reed'),
        0xee091c9f: ('After the Love Has Gone', 'Earth, Wind & Fire'),
        0xef6cf969: ('Erlkönig, Op. 1, D. 328', 'Franz Schubert'),
        0xef97457d: ("What's On Your Mind (Pure Energy)", 'Information Society'),
        0xf0c6bfec: ('Need a Little Time Off for Bad Behavior', 'David Allan Coe'),
        0xf1a2b0b3: ('Mangetout (The Dare Remix)', 'Wet Leg'),
        0xf1a67ef3: ("When You're in Love With a Beautiful Woman", 'Dr. Hook'),
        0xf1e104a9: ('Tojo', 'Kokoroko'),
        0xf2241fb2: ('Knuck If You Buck', 'Crime Mob ft. Lil Scrappy'),
        0xf508a8dc: ('Symphony No. 7 in A Major, Op. 92: II. Allegretto', 'Ludwig Van Beethoven'),
        0xf588243a: ('Like A Pimp', "David Banner ft. Lil' Flip"),
        0xf5e8e40d: ("Don't Come Home A-Drinkin' (With Lovin' On Your Mind)", 'Loretta Lynn'),
        0xf71c3679: ('Mystery', 'Miles Davis'),
        0xf85806bb: ('Concerto for Orchestra: I. Intrada Allegro maestoso', 'Witold Lutosławski'),
        0xf95e9a23: ('Me and my Chauffeur', 'Little Walter ft. Memphis Minnie'),
        0xf96000d7: ('GMA', 'JT'),
        0xf989c85d: ('Magic Gouyad #6', 'R Dydy'),
        0xfb50a9c6: ('FE!N', 'Travis Scott ft. Playboi Carti'),
        0xfe415bb5: ('Brenda Strokes', 'Fuck, Marry, Murder'),
        0xfef86394: ('Episode #403 - The Real Dimez', 'Drunk Kings'),
        0xff929559: ('INTERNET $TAR', 'Slayyyter'),
    }
    try:
        for row in path.read_text(encoding="utf-8-sig",errors="replace").splitlines():
            try:
                key,title,artist=row.split("\t",2)
                result[int(key,16)]=(title,artist)
            except ValueError:continue
    except OSError:log("music.vsmd unavailable")
    return result

# F1 demo content only. Live subtitles use the installed translation database.
_TW_SAMPLE=str.maketrans("们从边条听电风过长让带请单检查码头逻车现场标动视设暂","們從邊條聽電風過長讓帶請單檢查碼頭邏車現場標動視設暫")
def police_preview(data,ms,editing=False,offset=0):
    x,y,size,lang,opacity,_=struct.unpack_from("<6I",data,24836)
    rx,ry=struct.unpack_from("<II",data,38156)
    if editing and not struct.unpack_from("<I",data,38192)[0] and struct.unpack_from("<I",data,38184)[0] in (1,2):
        opacity=0
    d=dict(samples(ms,offset),opacity=opacity,voiceSize=struct.unpack_from("<I",data,38168)[0],x=x,y=y,size=size,rx=rx,ry=ry)
    for call in d['captions']:
        if editing and data[38256]&2:
            call['text']=call['stableText']=call['text'].translate(_TW_SAMPLE)
        if lang==2:call['text']=call['stableText']=call['sourceText']
        if lang:call['sourceText']=''
    return d

def deployment(v):
    if v.startswith("建议") or "倒地" in v:return
    aliases=(("战斗机","jet"),("狙击","sniper"),("绳降","rappel"),("NOOSE","国安局"),
             ("水警","水上单位"),("战术支援","战术单位"),("空中一号","空中单位"),
             ("空中二号","空中单位"),("空中支援","空中单位"))
    unit=next((name for token,name in aliases if token in v),None)
    if not unit:
        unit=next((u for u in ("空中单位","特警","战术单位","国安局","军方","坦克","路障","警犬","水上单位","海岸警卫队","警力") if u in v),None)
    if not unit:return
    for word,stage in (("不可用","unavailable"),("已撤离","withdrawn"),("撤离中","leaving"),
        ("返航中","leaving"),("已到场","on_scene"),("已设置","on_scene"),("待部署","pending"),
        ("部署中","deploying"),("在途","incoming"),("等待","pending"),("请求","pending"),
        ("拦截命令","ordered"),("绳降中","deploying"),("追踪中","on_scene"),("追捕中","on_scene")):
        if word in v:return unit,stage

def r6_color(value):
    v=value.lower().replace("_"," ")
    for name,cn in (("dark gray","深灰"),("dark grey","深灰"),("light faded indigo","浅蓝"),("indigo","靛蓝"),("black","黑"),("gray","灰"),("grey","灰"),("white","白"),("blue","蓝"),("lilac","淡紫"),("blond","金"),("brown","棕"),("ginger","红棕"),("red","红"),("beige","米"),("olive","橄榄绿"),("green","绿"),("orange","橙"),("purple","紫"),("pink","粉"),("yellow","黄"),("tan","黄褐"),("silver","银"),("khaki","卡其")):
        if name in v:return cn+"色"
    return ""

def r6_paint(rgb):
    if not re.fullmatch("[0-9a-f]{6}",rgb):return ""
    r,g,b=bytes.fromhex(rgb)
    if max(r,g,b)<43 and max(r,g,b)-min(r,g,b)<14:return "黑色"
    if max(r,g,b)-min(r,g,b)<20:return "白色" if r>224 else "银色" if r>160 else "深灰色" if r<85 else "灰色"
    import colorsys
    h,s,v=colorsys.rgb_to_hsv(r/255,g/255,b/255)
    if .16<h<.29 and v<.68:return "橄榄绿色"
    if .035<h<.12 and v<.65:return "棕色"
    return next(c for t,c in ((.04,"红色"),(.11,"橙色"),(.19,"黄色"),(.44,"绿色"),(.53,"青色"),(.71,"深蓝色" if v<.48 else "蓝色"),(.84,"紫色"),(.96,"粉色"),(1.1,"红色")) if h<t)

GEAR12 = {2309813: ('T恤', 'Light Blue', 1), 7326666: ('夹克', 'White & Black', 1), 9007152: ('短裤', 'Black', 2), 9352791: ('长裤', 'White Heather Melange & Navy', 2), 11180116: ('裙子', 'Cream & Black Polka Dot', 2), 14296188: ('帽子', 'Dark Gray Denim', 0), 14708415: ('T恤', 'Ivory', 1), 15415013: ('连帽衫', 'Black & Gold', 1), 16841455: ('长裤', 'Forest Green', 2), 17124492: ('衬衫', 'Blue Sealife Blocks', 1), 18700675: ('T恤', 'Navy', 1), 18791407: ('连帽衫', 'Stained Navy', 1), 20153457: ('上衣', 'Red', 1), 20522372: ('眼镜', 'Gray Tortoiseshell & Yellow', 0), 22473010: ('T恤', 'Cream', 1), 23185950: ('牛仔裤', 'Light Gray Wash Paisley', 2), 24006519: ('衬衫', 'Stained Green Plaid', 1), 27661958: ('上衣', 'White Ditsy Print', 1), 28899535: ('长裤', 'Sage Gray & Ivory Stripes', 2), 29708068: ('长裤', 'Dark Red & White', 2), 29835904: ('眼镜', 'Tortoiseshell & Black', 0), 31560198: ('帽子', 'Fern Green', 0), 34520255: ('眼镜', 'Purple Tiger & Black', 0), 34723404: ('短裤', 'Red', 2), 35661824: ('短裤', 'Magenta', 2), 35697183: ('上衣', 'Bright Green', 1), 36028949: ('眼镜', 'Yellow-Blue & Black', 0), 36871940: ('帽子', 'Black Munch Más', 0), 38773564: ('T恤', 'White', 1), 44076920: ('T恤', 'Black', 1), 45609986: ('帽子', 'Retro Pixelated', 0), 46210280: ('衬衫', 'Black', 1), 50332171: ('衬衫', 'Blue Painted Landscape', 1), 52452571: ('短裤', 'Black Botanical', 2), 54232192: ('连帽衫', 'Olive Paisley', 1), 55000121: ('上衣', 'Gray Space Dye Melange', 1), 58497091: ('T恤', 'Faded Strawberry', 1), 58723330: ('帽子', 'Black Munch Más', 0), 63872219: ('T恤', 'White', 1), 64672632: ('T恤', 'Black', 1), 65134411: ('长裤', 'Taupe', 2), 65381494: ('短裤', 'Black Botanical', 2), 66835398: ('T恤', 'Midnight Blue', 1), 70239771: ('短裤', 'Black', 2), 70352800: ('帽子', 'Baby Blue', 0), 71250564: ('衬衫', 'Blue Tropical Huts', 1), 74946812: ('夹克', 'Light Sand Wash', 1), 81266183: ('T恤', 'Black', 1), 84421045: ('T恤', 'Burgundy', 1), 85080569: ('衬衫', 'Orange & Red Plaid', 1), 86488391: ('长裤', 'Black', 2), 88970854: ('眼镜', 'Magenta', 0), 89208515: ('衬衫', 'Taupe Pinstripe', 1), 90242377: ('短裤', 'Blue Jellyfish', 2), 91541230: ('T恤', 'Black', 1), 92973299: ('上衣', 'Black', 1), 93695322: ('牛仔裤', 'Black Acid Wash', 2), 96203054: ('连帽衫', 'Red', 1), 97138446: ('短裤', 'Sun Bleached Black', 2), 97417750: ('衬衫', 'Brown & Gray Plaid', 1), 101304075: ('眼镜', 'Yellow & Black', 0), 104793486: ('眼镜', 'Gold & Purple', 0), 104824281: ('长裤', 'Black & Gold', 2), 110184270: ('短裤', 'Light Beige', 2), 112337640: ('眼镜', 'Clear Black & Blue', 0), 113297104: ('衬衫', 'Dark Gray Denim', 1), 114203431: ('帽子', 'Snow Leopard', 0), 114705846: ('牛仔裤', 'Medium Sand Wash', 2), 115284668: ('帽子', 'White', 0), 115656760: ('眼镜', 'Black & Brown', 0), 116630309: ('T恤', 'Red', 1), 117133349: ('裙子', 'Cow Print', 2), 118285783: ('上衣', 'Golden Yellow', 1), 121192040: ('长裤', 'Dark Brown', 2), 124662024: ('长裤', 'Golden Yellow', 2), 127504429: ('T恤', 'Black', 1), 132335434: ('连衣裙', 'Black', 1), 134458542: ('夹克', 'Light Sand Wash', 1), 134846778: ('T恤', 'Black', 1), 135033929: ('T恤', 'Stained White', 1), 135045015: ('长裤', 'Burgundy', 2), 140698265: ('长裤', 'Red', 2), 141033884: ('T恤', 'White', 1), 143129232: ('帽子', 'Neon Red & White', 0), 143955724: ('帽子', 'Raw Indigo Studded', 0), 147907062: ('T恤', 'White', 1), 148375745: ('短裤', 'Red Stained', 2), 149205292: ('牛仔裤', 'Black', 2), 151564216: ('眼镜', 'Charcoal & Black', 0), 152287375: ('帽子', 'Gray Olive Gingham', 0), 160847890: ('夹克', 'Ivory', 1), 162657409: ('上衣', 'Black', 1), 165247888: ('上衣', 'Black', 1), 165811166: ('帽子', 'Black', 0), 165960591: ('T恤', 'White & Foil', 1), 167804182: ('上衣', 'Black', 1), 170887612: ('长裤', 'Dark Blue & Cinnamon', 2), 171903380: ('上衣', 'Gray Space Dye Melange', 1), 172793709: ('T恤', 'White', 1), 174846539: ('衬衫', 'Faded Green & Cream', 1), 174897288: ('T恤', 'Neon Red', 1), 174970488: ('T恤', 'Tangerine', 1), 175485590: ('连帽衫', 'Pale Blue', 1), 175723502: ('毛衣', 'Soft Blue', 1), 175787025: ('夹克', 'Warm Taupe & Black', 1), 176332661: ('连帽衫', 'Burgundy', 1), 177108656: ('头盔', 'Brown & Gold Striped', 0), 177369648: ('帽子', 'Dark Brown Straw', 0), 177970889: ('T恤', 'Light Gray Heather Melange', 1), 178172308: ('夹克', 'Dark Faded Indigo', 1), 178909618: ('牛仔裤', 'Raw Indigo', 2), 183977677: ('T恤', 'White & Red', 1), 186371661: ('牛仔裤', 'Light Faded Indigo', 2), 187947763: ('帽子', 'White & Magenta', 0), 189814819: ('夹克', 'Snow Leopard', 1), 190425085: ('T恤', 'Stained Steel Blue', 1), 192101694: ('帽子', 'Gray Bleach Wash', 0), 192153601: ('短裤', 'Dark Blue Viscose', 2), 193901963: ('头盔', 'White & Black', 0), 195473427: ('眼镜', 'Gold & Brown', 0), 198955097: ('眼镜', 'Clear Chartreuse & Brown', 0), 204196134: ('衬衫', 'Black & Gold Bib', 1), 206395176: ('眼镜', 'Light Pink & Black', 0), 208066932: ('衬衫', 'Dark Indigo Denim Effect', 1), 208389999: ('夹克', 'Black, Beige & Red', 1), 208542729: ('连衣裙', 'Magenta Satin', 1), 212101942: ('帽子', 'White & Black', 0), 214824727: ('衬衫', 'Midnight Blue', 1), 215734816: ('T恤', 'Coral', 1), 216063353: ('帽子', 'Faded Black', 0), 217592150: ('衬衫', 'Cornflower Blue', 1), 218835482: ('帽子', 'Black Stag Logo', 0), 222081418: ('短裤', 'Scarlet & Palm Stripe', 2), 222223463: ('眼镜', 'Black, Pink & Green Abstract', 0), 225937924: ('衬衫', 'Baby Blue Pinstripe', 1), 226225440: ('短裤', 'Faded Maroon', 2), 229001733: ('长裤', 'Faded Indigo', 2), 229766948: ('裙子', 'Aquamarine Rhinestone', 2), 230035375: ('T恤', 'Cream Bunny Print', 1), 230434564: ('眼镜', 'Gold & Burgundy', 0), 231691994: ('牛仔裤', 'Dusty Blue Camo', 2), 233638033: ('连帽衫', 'Fuchsia', 1), 234766480: ('T恤', 'Black', 1), 235147617: ('长裤', 'Black & White Stripes', 2), 235617235: ('T恤', 'Black', 1), 235734089: ('短裤', 'Brown Disheveled', 2), 237143952: ('连帽衫', 'Baby Blue', 1), 242583571: ('连衣裙', 'Black', 1), 243964976: ('眼镜', 'Silver & Black', 0), 250563779: ('帽子', 'Faded Black', 0), 251021618: ('短裤', 'Black & Cream Mesh', 2), 252537603: ('T恤', 'Sun-Bleached Terracotta', 1), 252981774: ('帽子', 'Black', 0), 253471382: ('T恤', 'Sand', 1), 256517959: ('T恤', 'Dark Gray', 1), 257532598: ('头盔', 'Matte Green', 0), 259142346: ('T恤', 'White', 1), 259350629: ('眼镜', 'Bronze & Blue', 0), 261972511: ('T恤', 'Cream', 1), 262057832: ('面罩', 'Navy & Green Tiger Camo', 0), 263393255: ('牛仔裤', 'Black Leather', 2), 264013110: ('头盔', 'White', 0), 264824118: ('上衣', 'Black', 1), 276183947: ('帽子', 'Blue & White Paisley', 0), 279390690: ('T恤', 'Classic Blue', 1), 280024459: ('长裤', 'Olive', 2), 280112302: ('短裤', 'Dark Red & Black', 2), 280637588: ('帽子', 'Green & White', 0), 283805295: ('帽子', 'Gray Heather Melange', 0), 286990399: ('连帽衫', 'Midnight Blue', 1), 287027872: ('T恤', 'White, Shake That Mutha', 1), 287141149: ('T恤', 'Light Gray Heather Melange', 1), 290388280: ('短裤', 'Russet Seersucker', 2), 292524181: ('帽子', 'Light Teal', 0), 293612855: ('T恤', 'White & Red', 1), 294076279: ('T恤', 'Black', 1), 304188836: ('短裤', 'Olive', 2), 304649238: ('衬衫', 'Brown Camo', 1), 306953217: ('衬衫', 'Burgundy', 1), 308985708: ('帽子', 'Forest Green', 0), 312303403: ('上衣', 'Black', 1), 314572869: ('上衣', 'White', 1), 315166002: ('T恤', 'Pale Blue', 1), 315181424: ('长裤', 'Black, Lime & Blue', 2), 315354885: ('衬衫', 'Black Crochet & White Stripes', 1), 320989954: ('帽子', 'Gator Skin', 0), 321561260: ('T恤', 'White', 1), 322878377: ('眼镜', 'Neon Camo', 0), 323697560: ('T恤', 'White', 1), 326667749: ('短裤', 'Earthy Digital Camo', 2), 327118746: ('衬衫', 'Ivory & Burgundy', 1), 327234560: ('帽子', 'Dark Gray', 0), 329485980: ('眼镜', 'White, Pink & Teal Retro', 0), 333106253: ('短裤', 'Orange & White', 2), 335366802: ('帽子', 'White, Cyan & Orange', 0), 336302907: ('连衣裙', 'Purple & Green', 1), 342477607: ('T恤', 'Neon Red', 1), 342729958: ('衬衫', 'Red Octopus & Corals', 1), 343291004: ('衬衫', 'Black Embroidered', 1), 347238815: ('T恤', 'Faded Fuchsia', 1), 347355051: ('帽子', 'Dusty Blue', 0), 349161485: ('头盔', 'Gray & Lime Green', 0), 349203914: ('眼镜', 'Black-White & Teal', 0), 349288762: ('眼镜', 'Black & Blue', 0), 349374298: ('夹克', 'Olive', 1), 350737613: ('短裤', 'Earthy Green', 2), 351099884: ('眼镜', 'Pink & Black', 0), 351478279: ('上衣', 'White & Navy Striped', 1), 351647860: ('衬衫', 'Black Jacquard', 1), 351757117: ('衬衫', 'Gray Bleach Wash', 1), 351943169: ('夹克', 'Faded Gray', 1), 353345241: ('眼镜', 'Black & Blue Lens', 0), 354369378: ('眼镜', 'Yellow-Blue & Black', 0), 356525722: ('长裤', 'Red', 2), 356964459: ('上衣', 'White', 1), 359951436: ('帽子', 'Leafy Camo', 0), 364738377: ('T恤', 'Gray Moss', 1), 366516021: ('长裤', 'Black & Gray Stripe', 2), 366662876: ('衬衫', 'Light Faded Indigo', 1), 367262682: ('夹克', 'Black', 1), 371473350: ('长裤', 'Gray Camo', 2), 371671885: ('裙子', 'Muted Blue', 2), 376228162: ('T恤', 'Black & Gray', 1), 376293766: ('短裤', 'Almond & Gray Striped', 2), 376709669: ('眼镜', 'Green & Blue', 0), 377780557: ('眼镜', 'Brown Gator & Smoky', 0), 377876752: ('T恤', 'Black', 1), 378702057: ('裙子', 'Rich Olive Rhinestone', 2), 380118113: ('短裤', 'Red & White', 2), 382444589: ('T恤', 'Navy', 1), 382955424: ('眼镜', 'Green Tiger & Blue', 0), 382983548: ('衬衫', 'White & Black Striped', 1), 389238019: ('T恤', 'Faded Black', 1), 391073262: ('眼镜', 'White & Black', 0), 397378279: ('头盔', 'Gray & Lime Green', 0), 400287234: ('连帽衫', 'Gray & Black', 1), 401128348: ('眼镜', 'White, Pink & Teal Retro', 0), 401288368: ('眼镜', 'Gold & Brown', 0), 401628440: ('眼镜', 'Blue', 0), 404037283: ('衬衫', 'Gray & Blue Plaid', 1), 405096188: ('上衣', 'Rich Olive Broderie', 1), 406846615: ('牛仔裤', 'Medium Sand Wash', 2), 410792724: ('眼镜', 'Brown & Black', 0), 411113282: ('上衣', 'Black Space Dye Melange', 1), 414414085: ('帽子', 'Red & Navy', 0), 423800242: ('裙子', 'White & Black Stripe', 2), 425631466: ('夹克', 'Black & Aquamarine', 1), 432061865: ('上衣', 'Pale Chartreuse Glitter', 1), 433593708: ('T恤', 'Black', 1), 434073133: ('眼镜', 'Cedar & Yellow', 0), 435279531: ('帽子', 'Cream Woven', 0), 437149741: ('衬衫', 'Deep Green Linen', 1), 438858291: ('帽子', 'Moss Camo & White', 0), 440417703: ('T恤', 'White', 1), 441237488: ('T恤', 'Black', 1), 442876361: ('帽子', 'Deep Gray', 0), 447464416: ('衬衫', 'Muted Blue', 1), 448025103: ('夹克', 'Medium Sand Wash', 1), 450272501: ('帽子', 'Gray & Beige', 0), 450529186: ('帽子', 'Cream', 0), 452607878: ('T恤', 'Light Pink', 1), 454224395: ('长裤', 'Baby Blue', 2), 456562570: ('上衣', 'Burnt Orange', 1), 456873433: ('牛仔裤', 'Black', 2), 462225120: ('T恤', 'Burgundy', 1), 462472363: ('帽子', 'Black', 0), 462811751: ('牛仔裤', 'Black & Gold Tiger Print', 2), 465746610: ('连衣裙', 'Icy Blue', 1), 466477636: ('面罩', 'Paisley Pattern', 0), 467860872: ('连帽衫', 'Gray Heather Melange', 1), 468611597: ('牛仔裤', 'Medium Faded Indigo', 2), 469347593: ('上衣', 'Black Space Dye Melange', 1), 472274929: ('T恤', 'Light Gray Heather Melange', 1), 477694184: ('帽子', 'Ivory', 0), 479260983: ('牛仔裤', 'Light Faded Black', 2), 482572783: ('T恤', 'Turquoise', 1), 483294760: ('帽子', 'Turquoise & White', 0), 487089950: ('头盔', 'Iridescent Orange', 0), 491392586: ('夹克', 'Light Gray Heather Melange', 1), 491796923: ('眼镜', 'Silver & Purple', 0), 494971422: ('短裤', 'Light Gray Heather Melange', 2), 495108319: ('短裤', 'Black & White', 2), 495490045: ('帽子', 'White & Magenta', 0), 496911448: ('短裤', 'Ivory', 2), 497649939: ('T恤', 'Black', 1), 500937109: ('上衣', 'Tiger Print', 1), 501654306: ('眼镜', 'Magenta', 0), 502050034: ('短裤', 'Ivory Linen', 2), 502115820: ('衬衫', 'White', 1), 503994035: ('帽子', 'Black & White', 0), 504451424: ('T恤', 'White', 1), 506689877: ('衬衫', 'Blue', 1), 507027902: ('长裤', 'Black & Olive Patterned', 2), 509847535: ('连衣裙', 'Light Blue Crochet', 1), 511593279: ('帽子', 'Raspberry', 0), 512427053: ('帽子', 'Almond & Dark Red', 0), 513936796: ('T恤', 'Black', 1), 514022180: ('上衣', 'Black', 1), 515454100: ('眼镜', 'Black & Blue', 0), 522618005: ('T恤', 'Dark Gray', 1), 524137269: ('眼镜', 'Tortoiseshell, Black & Red', 0), 524365859: ('牛仔裤', 'Black Overdye', 2), 524668559: ('帽子', 'Neon Orange & White', 0), 526639967: ('短裤', 'Bright Teal & White', 2), 527021219: ('长裤', 'Rich Olive', 2), 527827737: ('眼镜', 'Neon Orange Ombré', 0), 530645867: ('眼镜', 'Black', 0), 531278860: ('连帽衫', 'Light Gray Heather Melange', 1), 532894322: ('衬衫', 'Blue & White Plaid', 1), 532997149: ('T恤', 'Vibrant Blue', 1), 539086416: ('连衣裙', 'Chartreuse Crepe', 1), 540619385: ('衬衫', 'Orange Gator Print', 1), 543253042: ('T恤', 'White & Red', 1), 547263893: ('上衣', 'Light Teal Glitter', 1), 547413706: ('T恤', 'Purple', 1), 551889401: ('短裤', 'Moss Green', 2), 553502207: ('衬衫', 'Black', 1), 558328113: ('上衣', 'Sandstone', 1), 560324950: ('连帽衫', 'Black', 1), 563442913: ('连衣裙', 'Plum', 1), 565495915: ('帽子', 'Brown', 0), 567448056: ('牛仔裤', 'Stone Gray & Black Stitching', 2), 567856197: ('T恤', 'Burgundy', 1), 568831273: ('T恤', 'Ivory', 1), 569772420: ('夹克', 'Faded Gray', 1), 570187378: ('上衣', 'White', 1), 572868029: ('面罩', 'Blue & Purple Geometric', 0), 573781463: ('短裤', 'Muted Brown Plaid', 2), 578479916: ('夹克', 'Dark Indigo Striped', 1), 578550049: ('长裤', 'Anthracite Snakeskin', 2), 583956398: ('眼镜', 'Mint & Black', 0), 585258638: ('牛仔裤', 'Raw Indigo', 2), 590884908: ('T恤', 'Orange', 1), 595735176: ('长裤', 'Gray Space Dye & White Stripe', 2), 597231518: ('T恤', 'Faded Black', 1), 597418956: ('长裤', 'Black', 2), 598410527: ('眼镜', 'Gray Camo', 0), 600593492: ('连帽衫', 'Gray Sweat Fleece', 1), 601134486: ('衬衫', 'White Lace', 1), 603327697: ('夹克', 'Light Faded Indigo', 1), 603795182: ('短裤', 'Green, Gray & Brown Camo', 2), 608195090: ('T恤', 'Coral', 1), 608352518: ('牛仔裤', 'Distressed Brown Leather', 2), 610154293: ('衬衫', 'Faded Light Indigo', 1), 610840775: ('连帽衫', 'Black', 1), 611643994: ('上衣', 'White & Navy Striped', 1), 612060433: ('头盔', 'Black Fiberglass', 0), 617371312: ('裙子', 'Light Sand Wash', 2), 620345784: ('衬衫', 'Gray Camo', 1), 621246947: ('衬衫', 'White', 1), 622899287: ('上衣', 'Faded Black & White', 1), 622900613: ('西装外套', 'Earthy Green', 1), 622934008: ('帽子', 'White & Green 420 Print', 0), 623915636: ('短裤', 'Faded Earthy Camo', 2), 624097291: ('上衣', 'Coral', 1), 624098838: ('帽子', 'Gray Moss Camo', 0), 625399255: ('短裤', 'Black Mesh & White Logo', 2), 628588224: ('眼镜', 'Gold & Violet', 0), 629897294: ('上衣', 'Blue Fish Camo', 1), 630861061: ('T恤', 'Light Gray Heather Melange', 1), 632311146: ('上衣', 'Chartreuse Sequin', 1), 632995979: ('上衣', 'Fuchsia', 1), 633684199: ('长裤', 'Midnight Blue & White Stripes', 2), 634771863: ('T恤', 'Warm Taupe', 1), 635791975: ('T恤', 'Faded Black', 1), 639936270: ('上衣', 'Mauve Striped', 1), 642749488: ('衬衫', 'Deep Gray & Beige', 1), 644007817: ('夹克', 'Medium Bleach Wash', 1), 647169039: ('牛仔裤', 'Light Gray Wash', 2), 648769450: ('T恤', 'Black', 1), 648863078: ('夹克', 'Medium Faded Indigo', 1), 650566615: ('衬衫', 'Red Tiger Print', 1), 650572773: ('帽子', 'White & Black', 0), 650716280: ('短裤', 'Black Nylon', 2), 653753583: ('眼镜', 'Black & Yellow', 0), 655799181: ('T恤', 'Stained White', 1), 656603459: ('短裤', 'Hickory Denim', 2), 660262831: ('T恤', 'Light Gray Heather Melange', 1), 661798347: ('眼镜', 'Rose Gold & Brown', 0), 663280520: ('T恤', 'White', 1), 664899884: ('眼镜', 'Orange Speckled & Black', 0), 666016818: ('衬衫', 'Black Silk', 1), 666032516: ('T恤', 'Black', 1), 668049345: ('夹克', 'Rich Olive', 1), 669074556: ('眼镜', 'Clear Gray & Blue', 0), 672786226: ('裙子', 'Burgundy', 2), 673518028: ('夹克', 'Leopard Print', 1), 675784187: ('长裤', 'Aquamarine', 2), 676755931: ('T恤', 'Black', 1), 677221490: ('帽子', 'Black', 0), 677493774: ('连帽衫', 'Dark Gray Heather Melange', 1), 678686860: ('T恤', 'Light Yellow', 1), 678943657: ('T恤', 'Stained Pink, Blue & Cream', 1), 680370125: ('短裤', 'Almond', 2), 684053902: ('头盔', 'Matte Black', 0), 684533218: ('上衣', 'Light Blue Glitter', 1), 686221975: ('眼镜', 'Gold & Olive', 0), 687910519: ('帽子', 'Black', 0), 690538132: ('T恤', 'Black & White', 1), 694146794: ('面罩', 'Putty', 0), 697660438: ('短裤', 'Light Yellow Nautical', 2), 700925228: ('短裤', 'Grass Green', 2), 701108962: ('T恤', 'White', 1), 704987935: ('衬衫', 'Light Beige Pinstripe', 1), 708263979: ('衬衫', 'Champagne Satin', 1), 709330968: ('眼镜', 'Tortoiseshell & Blue', 0), 709750113: ('眼镜', 'Gold & Blue', 0), 713232577: ('西装外套', 'Fuchsia', 1), 713785193: ('上衣', 'Black Space Dye Melange', 1), 714189013: ('夹克', 'Navy & Royal Blue', 1), 721873395: ('帽子', 'Faded Black', 0), 723243793: ('眼镜', 'Silver & Black', 0), 726006301: ('帽子', 'Light Gray Heather Melange', 0), 729780479: ('上衣', 'White', 1), 731210633: ('T恤', 'Pale Teal', 1), 731425511: ('夹克', 'Light Pink & Raspberry', 1), 732193971: ('短裤', 'Gray Digital Camo', 2), 734029062: ('帽子', 'Cheetah Print', 0), 734684306: ('夹克', 'Navy, Orange & Leather Sleeves', 1), 734840757: ('连衣裙', 'Black Crochet', 1), 735809937: ('长裤', 'Black', 2), 736274745: ('T恤', 'Navy & Red', 1), 736538563: ('短裤', 'Navy Floral', 2), 737063841: ('裙子', 'Tiger Print', 2), 739120423: ('牛仔裤', 'Light Gray Wash', 2), 740018004: ('短裤', 'White & Black', 2), 740096769: ('帽子', 'Black Woven', 0), 740881136: ('帽子', 'Olive & White', 0), 743004083: ('连帽衫', 'Light Gray Heather Melange', 1), 745184167: ('夹克', 'Ivory Leather', 1), 747014807: ('连衣裙', 'Black Oil Slick', 1), 750183463: ('T恤', 'Stained Steel Blue', 1), 752853206: ('帽子', 'Faded Red', 0), 753807416: ('帽子', 'Medium Bleach Wash', 0), 753822176: ('帽子', 'Olive Camo & Black', 0), 754350026: ('上衣', 'Black', 1), 754837630: ('上衣', 'Rainbow Tie Dye', 1), 756185927: ('帽子', 'Light with Black Band', 0), 757142637: ('短裤', 'Soft Blue', 2), 762115694: ('上衣', 'White', 1), 762620737: ('T恤', 'Light Gray Heather Melange', 1), 766145998: ('上衣', 'Dark Gray Heather Melange', 1), 766165324: ('牛仔裤', 'Gray Bleach Wash', 2), 766759464: ('上衣', 'Black & Taupe', 1), 770613254: ('眼镜', 'Black & Orange', 0), 770834322: ('T恤', 'Black', 1), 771381110: ('长裤', 'Black Distressed', 2), 774193006: ('上衣', 'Black Satin', 1), 777718051: ('短裤', 'Black', 2), 778595037: ('连衣裙', 'Anthracite Snakeskin', 1), 778963558: ('T恤', 'Ivory', 1), 781143607: ('短裤', 'Olive', 2), 781536163: ('衬衫', 'Medium Faded Indigo', 1), 783512210: ('眼镜', 'Leafy Camo & Orange', 0), 783518402: ('帽子', 'White & Red', 0), 783601490: ('衬衫', 'Gray Camo', 1), 785114814: ('T恤', 'Bright Teal & White', 1), 785686651: ('夹克', 'Taupe Suede', 1), 786256150: ('帽子', 'Deep Gray & White', 0), 786564846: ('T恤', 'White', 1), 787291239: ('眼镜', 'Black & Pink', 0), 788688164: ('帽子', 'Muted Red & Ivory', 0), 789048402: ('帽子', 'Deep Gray', 0), 792729512: ('长裤', 'Dark Brown', 2), 794917997: ('连帽衫', 'Light Gray Heather Melange', 1), 797144852: ('西装外套', 'Camel', 1), 797420250: ('上衣', 'Black Botanical', 1), 797518768: ('衬衫', 'Red Plaid', 1), 798144863: ('短裤', 'Almond & Gray Striped', 2), 802460538: ('眼镜', 'Neon Green Refractive', 0), 805432972: ('衬衫', 'Ivory', 1), 806683616: ('裙子', 'Ivory Crochet', 2), 810224655: ('短裤', 'Sun Bleached Gray Melange', 2), 810626455: ('衬衫', 'Blue & White Striped Edge', 1), 812091565: ('眼镜', 'Silver & Yellow', 0), 812679587: ('T恤', 'Black & Large Black Logo', 1), 814089314: ('眼镜', 'Gold & Gray', 0), 816387334: ('帽子', 'Red', 0), 816799157: ('T恤', 'White', 1), 819653957: ('衬衫', 'Yellow', 1), 821840820: ('T恤', 'Blue', 1), 822746196: ('牛仔裤', 'Medium Faded Indigo', 2), 822882073: ('帽子', 'Brown Leather', 0), 824590270: ('帽子', 'Ivory', 0), 828152872: ('夹克', 'Black Distressed Leather', 1), 828397892: ('长裤', 'Black Leather', 2), 828730092: ('短裤', 'Dark Faded Black', 2), 829783609: ('夹克', 'Raw Indigo', 1), 830437436: ('T恤', 'Light Gray Heather Melange', 1), 831386265: ('长裤', 'Aquamarine', 2), 833100190: ('连帽衫', 'Steel Gray', 1), 833638059: ('连帽衫', 'Light Gray Heather Melange', 1), 834249785: ('裙子', 'Leopard Print', 2), 834672481: ('长裤', 'Yellow & Brown Stripe', 2), 834906036: ('眼镜', 'Blue Ombré', 0), 836085730: ('上衣', 'Black US Flag', 1), 836430007: ('帽子', 'Fern Green', 0), 837201807: ('T恤', 'Deep Gray', 1), 837462202: ('夹克', 'Indigo', 1), 837591458: ('眼镜', 'Leafy Camo & Orange', 0), 838103845: ('夹克', 'Dark Faded Black', 1), 839856651: ('衬衫', 'Black Lace', 1), 840606893: ('T恤', 'Light Beige', 1), 840894296: ('上衣', 'Walnut Suede', 1), 843110466: ('眼镜', 'Olive & Blue', 0), 843443593: ('T恤', 'Stained Ivory', 1), 851561906: ('短裤', 'Walnut', 2), 857207835: ('T恤', 'Light Gray Heather Melange', 1), 858989058: ('帽子', 'Russet', 0), 863540955: ('上衣', 'Mint', 1), 863580349: ('T恤', 'White Heather Melange', 1), 864413973: ('上衣', 'Black Botanical', 1), 867075021: ('T恤', 'Off-White', 1), 867740937: ('夹克', 'Light Gray', 1), 870546176: ('上衣', 'Cornflower Blue', 1), 870749833: ('长裤', 'Black', 2), 872922194: ('短裤', 'Deep Blue', 2), 873052832: ('眼镜', 'Gray Geometric & Blue', 0), 874640731: ('裙子', 'Muted Green', 2), 875272027: ('眼镜', 'Leafy Camo & Brown', 0), 876011674: ('帽子', 'Blue Checkered', 0), 876776103: ('T恤', 'Navy', 1), 878337989: ('短裤', 'White & Red', 2), 879431485: ('帽子', 'Green Palms Print', 0), 882316512: ('T恤', 'Faded Black Modern Logo', 1), 882674998: ('眼镜', 'Black & Yellow', 0), 885274587: ('牛仔裤', 'Green Acid Wash', 2), 885808041: ('衬衫', 'Black Satin', 1), 886610784: ('眼镜', 'Black', 0), 889659462: ('背心', 'Gray Heather Melange', 1), 893571584: ('衬衫', 'Burgundy', 1), 894718621: ('T恤', 'Black', 1), 894741650: ('眼镜', 'Blue Speckled & Black', 0), 896390892: ('裙子', 'Tiger Print Rhinestone', 2), 896889650: ('帽子', 'Light Yellow', 0), 900570196: ('西装外套', 'Deep Gray Pinstripe', 1), 913726114: ('帽子', 'Black Woven', 0), 916545851: ('帽子', 'Light Gray Heather Melange', 0), 918378238: ('帽子', 'Black', 0), 921198401: ('短裤', 'Steel Gray Plaid', 2), 921920041: ('T恤', 'White', 1), 922272329: ('上衣', 'Blood Red', 1), 922456138: ('T恤', 'Ivory', 1), 924529133: ('帽子', 'Black & Orange', 0), 924585154: ('连帽衫', 'Light Blue', 1), 924690263: ('眼镜', 'Blue', 0), 926053447: ('帽子', 'Ecru Studded', 0), 927456943: ('连衣裙', 'Russet Crochet', 1), 929421023: ('短裤', 'Black', 2), 929791807: ('T恤', 'Ivory', 1), 932160260: ('长裤', 'Dark Brown & Beige', 2), 932683760: ('西装外套', 'Gray Moss', 1), 933266498: ('T恤', 'White', 1), 934220325: ('帽子', 'Blue Animal Print', 0), 934306934: ('上衣', 'Aquamarine', 1), 934378038: ('T恤', 'Black', 1), 938971685: ('夹克', 'Patch Detail Faded Indigo', 1), 946588407: ('帽子', 'Leafy Camo', 0), 946779844: ('长裤', 'Black', 2), 948934365: ('眼镜', 'Silver & Purple', 0), 949683315: ('上衣', 'Celestial Eyeball Design', 1), 950503521: ('眼镜', 'Classic Blue', 0), 952204274: ('连帽衫', 'Pale Blue', 1), 955317983: ('帽子', 'Black & White Checkered', 0), 956316116: ('眼镜', 'Yellow & Black', 0), 958309489: ('上衣', 'Honey', 1), 958548266: ('短裤', 'Brown Botanical', 2), 959001728: ('裙子', 'Black Rhinestone', 2), 960015473: ('上衣', 'Light Gray Heather Melange', 1), 964297476: ('夹克', 'Light Faded Black', 1), 967586814: ('衬衫', 'Indigo Denim Effect', 1), 973009694: ('连帽衫', 'Dusty Blue', 1), 975491131: ('T恤', 'Midnight Blue', 1), 976784443: ('上衣', 'White & Black Outline', 1), 978253180: ('帽子', 'Light Indigo', 0), 978494152: ('帽子', 'Yellow & Pink', 0), 982167279: ('长裤', 'Dusty Pink', 2), 986457092: ('T恤', 'Off-White', 1), 986762893: ('帽子', 'White & Cyan', 0), 988643349: ('T恤', 'Blue', 1), 989532195: ('上衣', 'Red', 1), 989622131: ('帽子', 'Light with Black Band', 0), 993824284: ('眼镜', 'White & Black', 0), 994633126: ('衬衫', 'Burgundy Satin', 1), 994947270: ('短裤', 'Midnight Blue', 2), 998924440: ('帽子', 'Light Teal & Yellow Mesh', 0), 999162477: ('衬衫', 'Satin Nola Speedboat Print', 1), 999546287: ('T恤', 'Light Pink', 1), 1003618613: ('T恤', 'Light Pink', 1), 1004954391: ('连帽衫', 'Muted Red', 1), 1005481273: ('长裤', 'Red & White', 2), 1006409134: ('面罩', 'Metallic Stars', 0), 1010103275: ('长裤', 'Chestnut Distressed', 2), 1015769855: ('衬衫', 'Brown Camo', 1), 1017509814: ('面罩', 'Yellow & Blue', 0), 1019216331: ('帽子', 'Faded Black', 0), 1023756381: ('牛仔裤', 'Dark Brown', 2), 1026927080: ('长裤', 'Sandstone', 2), 1027116304: ('衬衫', 'Green Gator Print', 1), 1027292506: ('T恤', 'White', 1), 1027309847: ('短裤', 'Black Overdye', 2), 1030187925: ('上衣', 'Gray Melange Lettuce Edge', 1), 1031793435: ('连衣裙', 'Ivory Crochet', 1), 1038256322: ('帽子', 'Deep Gray', 0), 1039316237: ('长裤', 'Gray Heather Melange', 2), 1039540819: ('帽子', 'Worn Black', 0), 1042786777: ('T恤', 'Deep Blue', 1), 1042986735: ('眼镜', 'Black', 0), 1045379497: ('牛仔裤', 'Faded Dark Indigo', 2), 1045651147: ('上衣', 'White & Orange Ombré', 1), 1045769780: ('连衣裙', 'Leopard Print', 1), 1049309415: ('眼镜', 'Platinum & Blue-Green', 0), 1050173005: ('上衣', 'Warm Gray', 1), 1050301029: ('夹克', 'Navy, Red & White', 1), 1054338088: ('衬衫', 'Light Indigo', 1), 1058960404: ('长裤', 'Blue', 2), 1060125769: ('长裤', 'Taupe', 2), 1061228165: ('帽子', 'Black Fish Logo', 0), 1061992665: ('牛仔裤', 'Medium Sand Wash', 2), 1062537153: ('短裤', 'Medium Faded Black', 2), 1066982349: ('眼镜', 'Gray & Blue', 0), 1067184412: ('上衣', 'Lilac Floral', 1), 1071229227: ('上衣', 'Black Oil Slick', 1), 1073265887: ('衬衫', 'Black', 1), 1085771295: ('帽子', 'Dark Faded Indigo', 0), 1086082301: ('长裤', 'Black', 2), 1087370491: ('帽子', 'Light Gray Melange & White', 0), 1088548532: ('衬衫', 'Off-White & Gray-Blue', 1), 1089815216: ('裙子', 'Faded Gray', 2), 1091160537: ('T恤', 'Mink', 1), 1091316546: ('T恤', 'New Navy', 1), 1092979573: ('T恤', 'Dark Green', 1), 1093352286: ('毛衣', 'Pewter', 1), 1093473851: ('T恤', 'Light Gray Heather Melange', 1), 1101928273: ('帽子', 'Black', 0), 1102777045: ('帽子', 'Red & Black', 0), 1105429696: ('T恤', 'White', 1), 1105450580: ('眼镜', 'Yellow, Mint & Blue', 0), 1107346069: ('夹克', 'Black & Leather Sleeves', 1), 1108682316: ('T恤', 'White', 1), 1110414206: ('帽子', 'White & Blue', 0), 1111799914: ('长裤', 'White & Gray', 2), 1112599529: ('帽子', 'Coastal Blue & White', 0), 1113436269: ('T恤', 'Light Yellow Ship Logo', 1), 1118000438: ('眼镜', 'Black & Blue', 0), 1118310922: ('T恤', 'White & Black', 1), 1121491233: ('夹克', 'Indigo Pinstripe', 1), 1123980520: ('夹克', 'Medium Faded Indigo', 1), 1126087458: ('头盔', 'Matte Black', 0), 1126464258: ('眼镜', 'Tortoiseshell & Blue', 0), 1127189814: ('T恤', 'Gray Space Dye Melange', 1), 1129199008: ('眼镜', 'Black & Smoky', 0), 1131368908: ('夹克', 'Fuchsia', 1), 1131845226: ('长裤', 'Dark Red', 2), 1136457739: ('牛仔裤', 'Medium Faded Indigo', 2), 1137753583: ('连帽衫', 'Fuchsia & Aquamarine', 1), 1138344769: ('衬衫', 'White Viscose', 1), 1139292361: ('西装外套', 'Black', 1), 1144476123: ('衬衫', 'Orange Ombré', 1), 1145371328: ('上衣', 'White Heather Melange', 1), 1146224564: ('短裤', 'Faded Red', 2), 1146636953: ('眼镜', 'Yellow, Mint & Blue', 0), 1148008386: ('帽子', 'Faded Red', 0), 1148036620: ('夹克', 'Tan', 1), 1148635336: ('牛仔裤', 'Muted Green', 2), 1149005582: ('上衣', 'Burgundy & Baby Blue', 1), 1150778607: ('眼镜', 'Black & Yellow', 0), 1152252620: ('短裤', 'Midnight Blue Pinstripe', 2), 1155262603: ('长裤', 'Gray Space Dye Melange', 2), 1157077525: ('面罩', 'Black Rib Knit', 0), 1158206557: ('T恤', 'White Diamanté', 1), 1158423261: ('眼镜', 'Walnut & Blue', 0), 1159262816: ('短裤', 'Leafy Camo', 2), 1159739053: ('短裤', 'Bright Teal', 2), 1161068448: ('上衣', 'Faded Black & White', 1), 1161423391: ('短裤', 'Teal Green Checkered', 2), 1161432134: ('眼镜', 'Black & Yellow', 0), 1162113404: ('短裤', 'Green & Gray Camo', 2), 1165971478: ('T恤', 'Black', 1), 1169742180: ('衬衫', 'Red Buffalo Plaid', 1), 1169954053: ('T恤', 'Classic Blue', 1), 1170293830: ('眼镜', 'Black, Orange & Green Geo', 0), 1170455409: ('上衣', 'Teal & Orange Brushstroke', 1), 1172537760: ('上衣', 'Black', 1), 1175829523: ('面罩', 'Mint', 0), 1177133112: ('帽子', 'White & Red', 0), 1178957742: ('连衣裙', 'White & Black Striped', 1), 1181069512: ('眼镜', 'Leafy Camo & Brown', 0), 1182549665: ('T恤', 'White', 1), 1183105485: ('帽子', 'Black', 0), 1183731724: ('T恤', 'White', 1), 1185405266: ('T恤', 'Pale Teal', 1), 1185802107: ('帽子', 'Tan Camo, Blue & White', 0), 1185957792: ('牛仔裤', 'Dark Sand Wash', 2), 1186187298: ('帽子', 'Midnight Blue', 0), 1186217849: ('眼镜', 'Yellow', 0), 1188370513: ('T恤', 'White', 1), 1190451666: ('头盔', 'Iridescent Green & Gold', 0), 1190677110: ('衬衫', 'Navy Botanical', 1), 1195240536: ('T恤', 'Faded Black Fluoro', 1), 1195813923: ('面罩', 'Light Blue', 0), 1197145294: ('T恤', 'Creased Off-White', 1), 1197826688: ('夹克', 'Dark Gray', 1), 1199130828: ('长裤', 'Midnight Blue', 2), 1200834854: ('上衣', 'White', 1), 1202985719: ('衬衫', 'Muted Blue', 1), 1204536256: ('长裤', 'Camel', 2), 1205148403: ('短裤', 'Black', 2), 1206270272: ('上衣', 'Light Blue Mesh', 1), 1207367650: ('上衣', 'Light Yellow', 1), 1208255905: ('T恤', 'White', 1), 1211608411: ('短裤', 'White Seersucker', 2), 1212481087: ('帽子', 'Seafoam Palm Print', 0), 1213685068: ('衬衫', 'Baby Blue & Brown Plaid', 1), 1219399924: ('连帽衫', 'Ruby Red', 1), 1221533309: ('帽子', 'Fern Green & White', 0), 1224507665: ('衬衫', 'New Navy Satin', 1), 1226111800: ('短裤', 'Faded Beige Digital Camo', 2), 1228551367: ('T恤', 'Neon Red', 1), 1229289746: ('T恤', 'Pale Blue', 1), 1229443413: ('牛仔裤', 'Medium Sand Wash', 2), 1229523055: ('上衣', 'Aquamarine', 1), 1230995562: ('帽子', 'Red', 0), 1231083785: ('T恤', 'Sandstone', 1), 1232304699: ('眼镜', 'White & Orange', 0), 1236272340: ('短裤', 'Black Pinstripe', 2), 1236872607: ('上衣', 'White', 1), 1238708782: ('T恤', 'Faded Gray', 1), 1239529098: ('帽子', 'Retro Pixelated', 0), 1241731353: ('牛仔裤', 'Bleached Indigo', 2), 1241995319: ('眼镜', 'White & Purple', 0), 1242760099: ('裙子', 'Black Pinstripe', 2), 1248341107: ('眼镜', 'Sandstone & Pink', 0), 1249379180: ('衬衫', 'Faded Dark Indigo', 1), 1249949147: ('T恤', 'Black & Large White Logo', 1), 1250511075: ('眼镜', 'Gold & Pink-Orange', 0), 1253182259: ('长裤', 'Black Linen', 2), 1254853200: ('眼镜', 'Dark Brown & Brown Lens', 0), 1254897902: ('眼镜', 'Gold & Yellow', 0), 1258776392: ('眼镜', 'Gray & Blue-Purple', 0), 1260578791: ('眼镜', 'Lilac & Brown', 0), 1261035303: ('帽子', 'Soft Blue', 0), 1261062245: ('眼镜', 'Violet & Black', 0), 1261231472: ('帽子', 'Red & Black', 0), 1262041861: ('T恤', 'Coral', 1), 1262207716: ('短裤', 'Chocolate', 2), 1266589584: ('T恤', 'Classic Blue', 1), 1267237296: ('帽子', 'White & Blue', 0), 1273467534: ('夹克', 'Medium Faded Indigo', 1), 1277339111: ('西装外套', 'Olive', 1), 1279155328: ('T恤', 'Dark Brown', 1), 1280578814: ('T恤', 'Black & White', 1), 1280748974: ('T恤', 'Faded Black', 1), 1280877998: ('帽子', 'Deep Blue', 0), 1280982298: ('短裤', 'Earthy Digital Camo', 2), 1288417704: ('西装外套', 'Anthracite Snakeskin', 1), 1294026653: ('帽子', 'Black, White & Pink', 0), 1294960485: ('短裤', 'Cornflower Blue', 2), 1295745862: ('T恤', 'White', 1), 1296712712: ('上衣', 'Leopard Print', 1), 1297410822: ('衬衫', 'Teal Cow Print', 1), 1299729005: ('长裤', 'Black', 2), 1303308997: ('头盔', 'Matte Brown', 0), 1303364038: ('帽子', 'Deep Gray Marquee', 0), 1305407477: ('上衣', 'Fuchsia Glitter', 1), 1307872073: ('牛仔裤', 'Medium Stonewash', 2), 1308382534: ('衬衫', 'Blue & White Grid Checked', 1), 1309033777: ('帽子', 'Aqua & Pink Camo', 0), 1309386152: ('T恤', 'Light Yellow', 1), 1309396385: ('连衣裙', 'Neon Orange', 1), 1314372159: ('T恤', 'Lime Green', 1), 1314392055: ('西装外套', 'Oyster Satin', 1), 1315102972: ('上衣', 'Bronze Glitter', 1), 1315479553: ('T恤', 'Distressed Amber', 1), 1317538738: ('T恤', 'Faded Charcoal', 1), 1317982814: ('眼镜', 'Cherry Red & Orange', 0), 1318906046: ('长裤', 'Gray Space Dye & White Stripe', 2), 1324090349: ('上衣', 'White & Gray', 1), 1325553165: ('牛仔裤', 'Black Overdye', 2), 1327487383: ('牛仔裤', 'Dark Faded Black', 2), 1328650861: ('衬衫', 'Dark Brown Floral', 1), 1331569819: ('T恤', 'Stained White', 1), 1335428766: ('眼镜', 'Silver & Black', 0), 1338239443: ('T恤', 'White Diamanté', 1), 1339411133: ('上衣', 'Ivory Glitter', 1), 1339775439: ('短裤', 'Black', 2), 1343902569: ('眼镜', 'Purple Tiger & Black', 0), 1344692741: ('夹克', 'Navy Zipped', 1), 1344816205: ('眼镜', 'Black & Smoky', 0), 1349857517: ('帽子', 'Stained Navy & White', 0), 1350907835: ('上衣', 'Icy Blue Broderie', 1), 1351667749: ('眼镜', 'Silver & Green', 0), 1357925446: ('帽子', 'Black & White', 0), 1358994737: ('裙子', 'Ivory Glitter', 2), 1359103418: ('裙子', 'Black Crochet', 2), 1363542798: ('眼镜', 'Blue & Black', 0), 1366135799: ('短裤', 'Beige', 2), 1366547730: ('短裤', 'Gray Digital Camo', 2), 1366980660: ('帽子', 'Orange & Blue', 0), 1369929179: ('眼镜', 'Mint, Pink & Blue', 0), 1372984057: ('裙子', 'White', 2), 1373725099: ('长裤', 'Olive', 2), 1377199637: ('眼镜', 'Mint, Pink & Blue', 0), 1377595606: ('衬衫', 'Blue & Purple Plaid', 1), 1378156840: ('面罩', 'Nude', 0), 1378571599: ('西装外套', 'Dark Slate', 1), 1381290547: ('T恤', 'Faded White', 1), 1385116213: ('裙子', 'Faded Gray', 2), 1386146036: ('帽子', 'Sand', 0), 1387976744: ('上衣', 'Light Gray Heather Melange', 1), 1388583723: ('衬衫', 'Brown Windowpane Plaid', 1), 1389915510: ('上衣', 'Black & White Striped', 1), 1392804516: ('眼镜', 'Clear & Pink', 0), 1393907435: ('西装外套', 'Taupe Pinstripe', 1), 1397010780: ('T恤', 'Midnight Blue', 1), 1398001617: ('T恤', 'Dark Olive', 1), 1401764285: ('衬衫', 'Dusty Blue Palm Print', 1), 1402259567: ('帽子', 'Dark Red & White', 0), 1403700274: ('眼镜', 'Clear Gray & Pink', 0), 1404021860: ('帽子', 'Dusty Blue', 0), 1404407943: ('上衣', 'Coral', 1), 1413936991: ('上衣', 'Gray Blue', 1), 1417034844: ('夹克', 'Deep Red', 1), 1421472865: ('夹克', 'Black & Fuchsia', 1), 1421827884: ('上衣', 'Black Space Dye Melange', 1), 1424210098: ('夹克', 'Raw Indigo', 1), 1424688576: ('衬衫', 'Ivory & Black', 1), 1425388158: ('T恤', 'Cream', 1), 1426068806: ('连帽衫', 'Iron Gray', 1), 1429955664: ('长裤', 'Ivory', 2), 1430820741: ('衬衫', 'Off-White & Green', 1), 1432219552: ('夹克', 'Green Acid Wash', 1), 1432296985: ('帽子', 'Dark Red & White', 0), 1434078651: ('帽子', 'Chocolate Woven', 0), 1434433465: ('T恤', 'Black & Gold', 1), 1445630740: ('眼镜', 'Black & Smoky', 0), 1446359454: ('T恤', 'Black', 1), 1448437418: ('上衣', 'White', 1), 1448443513: ('短裤', 'Cinnamon Gothic Script', 2), 1449027181: ('连帽衫', 'Light Gray Heather Melange', 1), 1449159919: ('毛衣', 'Burgundy & Cream', 1), 1449780699: ('毛衣', 'Black', 1), 1450024300: ('牛仔裤', 'Raw Indigo', 2), 1450031389: ('T恤', 'White', 1), 1451206738: ('牛仔裤', 'Medium Faded Black', 2), 1452652216: ('T恤', 'Light Gray Heather Melange', 1), 1453165582: ('长裤', 'Black & White', 2), 1453878571: ('牛仔裤', 'Light Faded Indigo', 2), 1460733721: ('帽子', 'Black & Red', 0), 1462036202: ('眼镜', 'Black Geometric & Blue', 0), 1462653054: ('T恤', 'Light Gray Heather Melange', 1), 1470601882: ('连帽衫', 'Light Gray Heather Melange', 1), 1472167846: ('眼镜', 'Silver & Smoky', 0), 1473100302: ('连帽衫', 'Black', 1), 1477015801: ('T恤', 'Stained White', 1), 1477773764: ('夹克', 'Bright Teal Zipped', 1), 1479865725: ('T恤', 'Red', 1), 1480193419: ('T恤', 'White', 1), 1480637691: ('T恤', 'Gray & Pink-Orange Ombré', 1), 1480741214: ('T恤', 'Black', 1), 1483849154: ('帽子', 'Slate, Brown & White', 0), 1484605053: ('眼镜', 'Walnut', 0), 1485252317: ('长裤', 'Russet Linen', 2), 1486789838: ('夹克', 'Black & White Reflective', 1), 1488046342: ('眼镜', 'Burnt Orange & Blue Lens', 0), 1489822081: ('面罩', 'Navy, Red & Silver', 0), 1494326755: ('短裤', 'Olive Linen', 2), 1494684121: ('短裤', 'Blue Checkered', 2), 1494796142: ('T恤', 'Light Pink', 1), 1495461579: ('衬衫', 'Beige Botanical', 1), 1496528751: ('帽子', 'Faded Black', 0), 1498250106: ('帽子', 'Earthy Green', 0), 1500513430: ('夹克', 'Black & White', 1), 1505483289: ('上衣', 'White', 1), 1506577874: ('短裤', 'Blue Ombré', 2), 1507699424: ('眼镜', 'White, Red & Gray Geo', 0), 1510044360: ('牛仔裤', 'Light Gray Wash', 2), 1510659456: ('T恤', 'Light Gray Heather Melange', 1), 1512416894: ('T恤', 'White, Tonight We Funk', 1), 1513682755: ('夹克', 'Gray Moss Suede', 1), 1515886828: ('T恤', 'Baby Blue', 1), 1516214514: ('T恤', 'Off-White', 1), 1516660864: ('帽子', 'Black', 0), 1518776675: ('T恤', 'White Melange & Magenta', 1), 1523292608: ('短裤', 'Coral', 2), 1525175128: ('T恤', 'Black & Blue', 1), 1525806687: ('T恤', 'Stained White', 1), 1532036259: ('眼镜', 'Black & Yellow', 0), 1534512726: ('衬衫', 'White & Gold Geo Collar', 1), 1536042183: ('帽子', 'Blue', 0), 1541456650: ('短裤', 'Gray Gradient Mesh & Red Logo', 2), 1543054584: ('短裤', 'Light Gray Heather Melange', 2), 1543858132: ('T恤', 'Cranberry', 1), 1547291752: ('帽子', 'Deep Olive', 0), 1548164658: ('头盔', 'Space Gray', 0), 1548677611: ('衬衫', 'White & Brown Striped', 1), 1549837320: ('西装外套', 'Navy Velvet', 1), 1550164646: ('帽子', 'Violet & Yellow', 0), 1551950453: ('上衣', 'Gold Chain Bolts', 1), 1553124614: ('T恤', 'Red', 1), 1555170817: ('衬衫', 'Cream & Orange Plaid', 1), 1556520980: ('T恤', 'Light Yellow', 1), 1556792424: ('T恤', 'Black', 1), 1557405851: ('短裤', 'Leafy Camo', 2), 1557485516: ('帽子', 'Desert Camo', 0), 1561301656: ('眼镜', 'Rose Gold & Amber', 0), 1561993230: ('帽子', 'Honey', 0), 1567248268: ('连衣裙', 'Bronze Snakeskin Sequin', 1), 1570239765: ('裙子', 'Almond & Orange Striped', 2), 1573403291: ('夹克', 'Deep Gray', 1), 1573462745: ('帽子', 'Grass Green & White', 0), 1574885471: ('短裤', 'Camo', 2), 1576193482: ('上衣', 'Black & White', 1), 1576285354: ('眼镜', 'Blue & Black', 0), 1578040103: ('T恤', 'Black', 1), 1579650313: ('长裤', 'White Heather Melange', 2), 1580419397: ('帽子', 'Stone', 0), 1580553339: ('西装外套', 'Warm Gray', 1), 1583754656: ('T恤', 'Dusty Blue', 1), 1589145937: ('长裤', 'Ivory', 2), 1591769811: ('牛仔裤', 'Bleached Black', 2), 1592730082: ('眼镜', 'Gold & Violet', 0), 1594987945: ('长裤', 'Olive', 2), 1598503358: ('裙子', 'Light Teal Glitter', 2), 1600875144: ('T恤', 'Dark Blue Est. 1869', 1), 1600949824: ('头盔', 'Gray Digital Camo', 0), 1601558808: ('上衣', 'Earthy Green Camo', 1), 1602192694: ('T恤', 'White', 1), 1602446701: ('帽子', 'Green Acid Wash', 0), 1603029330: ('T恤', 'Bright Teal', 1), 1605180268: ('帽子', 'Earthy Green', 0), 1606312979: ('短裤', 'Black & White', 2), 1609136637: ('短裤', 'Black & Black Logo', 2), 1610134232: ('衬衫', 'Sand Buffalo Plaid', 1), 1611779906: ('帽子', 'Coral & White', 0), 1612087538: ('裙子', 'Indigo Checkered', 2), 1614445282: ('眼镜', 'Black & Purple', 0), 1614995253: ('T恤', 'Classic Blue', 1), 1616061900: ('短裤', 'Fuchsia', 2), 1617485179: ('短裤', 'Blue Ombré', 2), 1617849911: ('帽子', 'Black & White', 0), 1618801138: ('西装外套', 'Pewter Pinstripe', 1), 1619681176: ('T恤', 'Stained White', 1), 1619712939: ('帽子', 'Red & White', 0), 1620164563: ('帽子', 'Black', 0), 1623052191: ('连衣裙', 'Black, White & Gold', 1), 1624913272: ('眼镜', 'Black & Orange', 0), 1629020922: ('牛仔裤', 'Ecru', 2), 1632546108: ('帽子', 'Forest Camo', 0), 1635438971: ('上衣', 'White', 1), 1635479680: ('T恤', 'Ivory', 1), 1637216152: ('短裤', 'Black & White', 2), 1639071598: ('衬衫', 'Tropical Leaf Print', 1), 1639988048: ('长裤', 'Black & White', 2), 1641824234: ('连衣裙', 'Anthracite Snakeskin', 1), 1643177879: ('裙子', 'Russet Crochet', 2), 1643851401: ('帽子', 'Medium Bleach Wash', 0), 1644369399: ('眼镜', 'Silver & Black', 0), 1644969452: ('短裤', 'Taupe', 2), 1646769363: ('牛仔裤', 'Indigo Checkered', 2), 1647951666: ('夹克', 'Faded Slate Gray', 1), 1654357311: ('牛仔裤', 'Dark Faded Black', 2), 1655573107: ('T恤', 'Leafy Camo', 1), 1656411512: ('帽子', 'Purple Camo & Black', 0), 1659318389: ('T恤', 'White', 1), 1661612808: ('衬衫', 'Off-White & Ocher', 1), 1662333265: ('连衣裙', 'Dark Taupe', 1), 1664886058: ('连衣裙', 'Black Floral Diamanté', 1), 1665883995: ('眼镜', 'Gold & Amber', 0), 1667180149: ('短裤', 'Steel Gray', 2), 1669851225: ('帽子', 'Black', 0), 1670624884: ('裙子', 'Black', 2), 1671436192: ('衬衫', 'Pale Teal', 1), 1674957013: ('T恤', 'Rich Olive', 1), 1674973837: ('T恤', 'Black', 1), 1678617978: ('T恤', 'White', 1), 1679019529: ('帽子', 'Slate, Brown & White', 0), 1679327155: ('连衣裙', 'Deep Green', 1), 1679708367: ('T恤', 'Apricot', 1), 1683108904: ('牛仔裤', 'Dark Faded Indigo', 2), 1687228703: ('T恤', 'Black & Foil', 1), 1688801682: ('长裤', 'Storm Gray', 2), 1690785369: ('帽子', 'Indigo & Beige Mesh', 0), 1693179650: ('眼镜', 'Gray Camo', 0), 1693253277: ('帽子', 'Olive Camo', 0), 1694746825: ('头盔', 'Matte Green Star', 0), 1695665202: ('眼镜', 'Maroon & Black', 0), 1696554815: ('T恤', 'Light Blue', 1), 1696690898: ('面罩', 'Mint', 0), 1697061437: ('眼镜', 'Black & Brown', 0), 1700007646: ('上衣', 'Leafy Camo', 1), 1700236702: ('T恤', 'Black', 1), 1700734809: ('眼镜', 'Brown & Black', 0), 1702378726: ('眼镜', 'Aqua & Black', 0), 1706021182: ('T恤', 'Black & White Striped', 1), 1707630737: ('T恤', 'Faded Black', 1), 1708682706: ('T恤', 'White', 1), 1708864718: ('上衣', 'Storm Gray', 1), 1709171496: ('衬衫', 'Black & Gold Geo Collar', 1), 1709548738: ('帽子', 'Turquoise & White', 0), 1712494261: ('衬衫', 'Blue Beach Tile', 1), 1712675500: ('上衣', 'Worn White', 1), 1716683965: ('牛仔裤', 'Light Faded Indigo', 2), 1717123139: ('夹克', 'Red', 1), 1717319124: ('上衣', 'White', 1), 1718259108: ('帽子', 'White', 0), 1719971697: ('T恤', 'Ivory', 1), 1722358358: ('帽子', 'Gator Skin', 0), 1724511196: ('长裤', 'Stone', 2), 1729305573: ('T恤', 'Gray Moss', 1), 1730859862: ('帽子', 'Olive & White', 0), 1730912361: ('夹克', 'Black, Orange & Yellow', 1), 1735152332: ('上衣', 'Red Paisley', 1), 1740535098: ('眼镜', 'Black & Black', 0), 1742943006: ('帽子', 'Light Multi Stripe', 0), 1743417663: ('T恤', 'Deep Gray', 1), 1744907988: ('连帽衫', 'Midnight Blue', 1), 1746367636: ('短裤', 'Green & Gray Camo', 2), 1747574029: ('T恤', 'White', 1), 1748933386: ('短裤', 'Earthy Camo', 2), 1749398536: ('短裤', 'Black', 2), 1749868011: ('T恤', 'Faded Black', 1), 1750820190: ('T恤', 'Faded Black & Red', 1), 1752489080: ('衬衫', 'White Embroidered', 1), 1755334272: ('眼镜', 'Orange & Blue', 0), 1756029138: ('长裤', 'Fuchsia', 2), 1764400973: ('衬衫', 'Forest Green Tiled', 1), 1768981610: ('连衣裙', 'Red Snakeskin Sequin', 1), 1771027782: ('西装外套', 'Anthracite Snakeskin', 1), 1772131103: ('牛仔裤', 'Light Gray Wash', 2), 1773769549: ('牛仔裤', 'Dark Faded Indigo', 2), 1773891883: ('面罩', 'Wings of Flame', 0), 1779364039: ('短裤', 'Leopard Print', 2), 1779538183: ('夹克', 'Leopard Print', 1), 1783697757: ('牛仔裤', 'Raw Indigo', 2), 1785465637: ('连帽衫', 'Dark Blue & Red', 1), 1788867425: ('帽子', 'Cream & Denim Heart', 0), 1789662965: ('眼镜', 'Blue & Black', 0), 1790248170: ('长裤', 'Light Pink Ombré', 2), 1791069937: ('夹克', 'Black', 1), 1795299580: ('眼镜', 'Violet & Black', 0), 1795613775: ('帽子', 'Dark Gray', 0), 1796129092: ('连衣裙', 'Icy Blue', 1), 1805574873: ('帽子', 'Red & Navy', 0), 1806062422: ('衬衫', 'Deep Green Viscose', 1), 1808418387: ('T恤', 'White', 1), 1808488097: ('夹克', 'Green Acid Wash', 1), 1811922622: ('眼镜', 'Black & Yellow', 0), 1812107044: ('夹克', 'Red & White', 1), 1812282433: ('T恤', 'White', 1), 1812872271: ('T恤', 'Cream', 1), 1816314423: ('帽子', 'Indigo & Red', 0), 1816946039: ('帽子', 'Black & Yellow', 0), 1817479282: ('T恤', 'Deep Gray', 1), 1817900863: ('连帽衫', 'Light Gray Heather Melange', 1), 1820026750: ('衬衫', 'Black Botanical', 1), 1820254532: ('帽子', 'Cornflower Blue & White', 0), 1821588815: ('短裤', 'Red, White & Navy', 2), 1823231797: ('上衣', 'Black & Pink Floral', 1), 1823631491: ('帽子', 'Dark & Vibrant Blue', 0), 1825400689: ('T恤', 'Black', 1), 1830434179: ('面罩', 'White & Red Wires', 0), 1831794661: ('T恤', 'Bright Teal & White', 1), 1834337793: ('连帽衫', 'Navy', 1), 1838048869: ('短裤', 'Neon Pink', 2), 1840289766: ('衬衫', 'Brown Botanical', 1), 1840997808: ('T恤', 'Vibrant Blue', 1), 1842487771: ('T恤', 'Neon Orange', 1), 1843003616: ('长裤', 'Tan', 2), 1844931090: ('连衣裙', 'Black Leather', 1), 1846395662: ('短裤', 'Cedar', 2), 1847731344: ('衬衫', 'Rainbow Vintage Map', 1), 1848286647: ('帽子', 'Light Teal', 0), 1849111540: ('长裤', 'Black', 2), 1851665418: ('牛仔裤', 'Medium Sand Wash', 2), 1853001129: ('西装外套', 'Midnight Blue', 1), 1853848494: ('T恤', 'Black', 1), 1857997101: ('衬衫', 'Black', 1), 1858485559: ('短裤', 'White US Flag', 2), 1859437672: ('眼镜', 'Orange-Brown & Pink', 0), 1865466967: ('牛仔裤', 'Light Faded Indigo', 2), 1866496802: ('短裤', 'Orange Ombré', 2), 1868377833: ('连衣裙', 'Black & Pink Floral Glitter', 1), 1869542078: ('T恤', 'White', 1), 1873227416: ('牛仔裤', 'Dark Sand Wash', 2), 1881493094: ('T恤', 'Muted Indigo', 1), 1882495245: ('眼镜', 'Black & Smoky', 0), 1882615145: ('帽子', 'Gray Camo', 0), 1883341525: ('T恤', 'White', 1), 1886604945: ('帽子', 'Black', 0), 1888269066: ('眼镜', 'Black', 0), 1889725464: ('T恤', 'Gray Moss', 1), 1890121829: ('短裤', 'Black Botanical', 2), 1890640033: ('连帽衫', 'White Hunting Camo', 1), 1890834230: ('长裤', 'White', 2), 1891352878: ('短裤', 'Bright Orange', 2), 1894293405: ('眼镜', 'Gold, Silver & Black', 0), 1897839682: ('短裤', 'Black', 2), 1899475663: ('衬衫', 'Burgundy Leaf Print', 1), 1899625272: ('眼镜', 'Silver & Chartreuse', 0), 1900114309: ('衬衫', 'Blue Gator Print', 1), 1901576545: ('连衣裙', 'Ruby Red', 1), 1902079957: ('裙子', 'Deep Red', 2), 1902561746: ('帽子', 'Faded Black & White', 0), 1902764543: ('连帽衫', 'Tangerine', 1), 1907770056: ('长裤', 'Black & White Stripe', 2), 1913129466: ('T恤', 'Port Red', 1), 1915253462: ('上衣', 'White & Pink Striped', 1), 1916793162: ('帽子', 'Black', 0), 1917806025: ('牛仔裤', 'Dark Faded Indigo', 2), 1918321654: ('长裤', 'Navy & White Stripe', 2), 1919227906: ('眼镜', 'Brown & Olive', 0), 1921892753: ('夹克', 'Sun Bleached Indigo', 1), 1923528962: ('夹克', 'Light Sage', 1), 1923927008: ('T恤', 'White', 1), 1928933449: ('T恤', 'Faded Black', 1), 1929349565: ('T恤', 'Aqua', 1), 1932039379: ('眼镜', 'Classic Blue', 0), 1934016262: ('眼镜', 'Silver & Green', 0), 1934329336: ('牛仔裤', 'Dark Brown', 2), 1935331957: ('衬衫', 'Icy Blue', 1), 1935886578: ('上衣', 'Light Blue & Purple Ombré', 1), 1936915918: ('T恤', 'Black', 1), 1938186267: ('眼镜', 'Silver & Smoky', 0), 1939539270: ('长裤', 'White', 2), 1940552613: ('T恤', 'White', 1), 1943658371: ('长裤', 'Anthracite & White', 2), 1948635878: ('帽子', 'Red & White', 0), 1948714705: ('T恤', 'Burgundy', 1), 1951543019: ('T恤', 'Black', 1), 1954960175: ('西装外套', 'Black', 1), 1958950896: ('牛仔裤', 'Dark Faded Indigo', 2), 1961351040: ('帽子', 'Worn Green Camo', 0), 1968977224: ('衬衫', "Burgundy Trouard's", 1), 1972055527: ('夹克', 'Burgundy Suede', 1), 1972352512: ('T恤', 'White', 1), 1973384296: ('T恤', 'Black', 1), 1976799301: ('T恤', 'White', 1), 1977116678: ('T恤', 'Taupe', 1), 1979236700: ('长裤', 'Gray Space Dye Melange', 2), 1979808084: ('T恤', 'Faded Red', 1), 1979854778: ('帽子', 'Light Yellow', 0), 1981699178: ('短裤', 'Muted Green Distressed', 2), 1984027643: ('上衣', 'White & Blue Camo', 1), 1988299219: ('帽子', 'Black Mesh & Red Flames', 0), 1990325425: ('T恤', 'Black', 1), 1991260669: ('衬衫', 'Blue, Red & White Plaid', 1), 1991925392: ('短裤', 'Ivory Viscose', 2), 1993363927: ('T恤', 'Pale Blue', 1), 1993552348: ('上衣', 'Black', 1), 1993568689: ('衬衫', 'Olive & Green Striped', 1), 1993824333: ('帽子', 'Dark & Vibrant Blue', 0), 1993841464: ('T恤', 'Neon Red', 1), 1998098631: ('帽子', 'Black & Pink', 0), 2004626434: ('牛仔裤', 'Medium Sand Wash', 2), 2005030944: ('上衣', 'Dark Gray Heather Melange', 1), 2005739314: ('牛仔裤', 'Medium Faded Indigo', 2), 2005834393: ('短裤', 'Forest Green & Gold', 2), 2005963518: ('面罩', 'White & Red Spikes', 0), 2007044759: ('眼镜', 'Silver & Brown', 0), 2007824364: ('T恤', 'Light Blue', 1), 2009549418: ('上衣', 'Midnight Blue', 1), 2010482267: ('上衣', 'Teal Glitter', 1), 2011807682: ('眼镜', 'Gold & Green', 0), 2011824086: ('帽子', 'Forest Camo', 0), 2012832014: ('短裤', 'Blue Viscose', 2), 2013561837: ('T恤', 'White', 1), 2015975786: ('上衣', 'White Heather Melange', 1), 2016250583: ('上衣', 'Coral', 1), 2018376236: ('T恤', 'Light Yellow', 1), 2021383229: ('连帽衫', 'Cool Blue', 1), 2024496732: ('短裤', 'Ruby Red', 2), 2025534882: ('眼镜', 'Light Pink & Black', 0), 2027955700: ('上衣', 'Light Gray Heather Melange', 1), 2028304075: ('帽子', 'Black & White', 0), 2028667169: ('T恤', 'Black', 1), 2029204494: ('长裤', 'Light Yellow', 2), 2029289122: ('T恤', 'Burgundy', 1), 2033225858: ('帽子', 'Black', 0), 2035499109: ('T恤', 'Faded Black', 1), 2035648353: ('衬衫', 'Gray Plaid', 1), 2037531182: ('牛仔裤', 'Light Sand Wash', 2), 2042980554: ('眼镜', 'Blue', 0), 2043531886: ('长裤', 'Dark Red', 2), 2044531967: ('帽子', 'Moss Green', 0), 2046744121: ('T恤', 'White', 1), 2054023864: ('上衣', 'Olive', 1), 2054670203: ('眼镜', 'Blue Speckled & Black', 0), 2055093864: ('衬衫', 'Icy Blue & Eggplant', 1), 2055166500: ('短裤', 'Ivory', 2), 2055340933: ('上衣', 'Faded Gray Heather Melange', 1), 2056615867: ('长裤', 'Cornflower Blue', 2), 2057202165: ('眼镜', 'Clear & Green Lens', 0), 2058328022: ('牛仔裤', 'Black Overdye', 2), 2059928073: ('T恤', 'Stained White Heather Melange', 1), 2061709741: ('眼镜', 'Tortoiseshell & Brown', 0), 2065879639: ('帽子', 'Earthy Green', 0), 2066603463: ('眼镜', 'Gold & Pink-Orange', 0), 2067399931: ('衬衫', 'Almond & Gray Striped', 1), 2068494578: ('面罩', 'Nude', 0), 2068515652: ('衬衫', 'Faded Red & Blue Plaid', 1), 2068540842: ('短裤', 'Blue & White', 2), 2069009637: ('长裤', 'Ivory', 2), 2069388303: ('T恤', 'White', 1), 2074452736: ('T恤', 'Black', 1), 2074664942: ('眼镜', 'Magenta & Black', 0), 2077709881: ('夹克', 'Dark Faded Indigo', 1), 2077825573: ('牛仔裤', 'Light Faded Black', 2), 2078067147: ('夹克', 'Black, White & Blue', 1), 2079012788: ('牛仔裤', 'Faded Gray', 2), 2080651234: ('牛仔裤', 'Dark Faded Black', 2), 2081379627: ('眼镜', 'Gold & Black Lens', 0), 2082347276: ('牛仔裤', 'Medium Faded Indigo', 2), 2085249214: ('短裤', 'Dark Gray', 2), 2085405105: ('夹克', 'Black', 1), 2087083745: ('上衣', 'Midnight Blue & Camo', 1), 2087290869: ('帽子', 'Black & Yellow', 0), 2088021814: ('连帽衫', 'White', 1), 2088979017: ('连衣裙', 'Cinnamon', 1), 2089056811: ('眼镜', 'Gold Polarized', 0), 2091105343: ('眼镜', 'Black & Pink', 0), 2091800419: ('短裤', 'Gray Hunting Camo', 2), 2094719316: ('T恤', 'Classic Blue', 1), 2096885702: ('长裤', 'Earthy Green Linen', 2), 2097563766: ('牛仔裤', 'Deep Red', 2), 2098497410: ('T恤', 'Faded Black', 1), 2100931380: ('衬衫', 'White Satin', 1), 2102926545: ('T恤', 'Fuchsia & Aquamarine', 1), 2103006443: ('短裤', 'Orange Ombré', 2), 2103969102: ('短裤', 'Flat Gray Sand Wash', 2), 2105294991: ('夹克', 'Medium Sand Wash', 1), 2105461998: ('眼镜', 'Navy', 0), 2105807072: ('面罩', 'Wings of Flame', 0), 2106518433: ('牛仔裤', 'Blossom Pink', 2), 2106767328: ('牛仔裤', 'Medium Bleach Wash', 2), 2107775035: ('面罩', 'Weathered Red', 0), 2109775083: ('T恤', 'White', 1), 2110229935: ('上衣', 'Plum', 1), 2111902873: ('长裤', 'Black & White', 2), 2112354265: ('衬衫', 'Terracotta Striped', 1), 2115095634: ('连衣裙', 'Light Blue Glitter', 1), 2116060947: ('T恤', 'Taupe', 1), 2116336910: ('裙子', 'Indigo Pinstripe', 2), 2118929895: ('连衣裙', 'Cornflower Blue', 1), 2120149721: ('T恤', 'Stained Taupe', 1), 2123524035: ('帽子', 'Black & Yellow', 0), 2124134657: ('牛仔裤', 'Raw Indigo', 2), 2125218719: ('T恤', 'Storm Gray', 1), 2125413411: ('牛仔裤', 'Medium Bleach Wash', 2), 2127577201: ('夹克', 'Cedar Suede', 1), 2128147497: ('连帽衫', 'Light Gray Heather Melange', 1), 2132329288: ('T恤', 'Light Gray Heather Melange', 1), 2134189140: ('T恤', 'White', 1), 2134738409: ('帽子', 'Olive Camo', 0), 2135682532: ('裙子', 'Yellow Plaid', 2), 2137955148: ('T恤', 'Off-White', 1), 2138619101: ('长裤', 'Black', 2), 2141852065: ('T恤', 'Stained Faded Black', 1), 2144520757: ('衬衫', 'Yellow Greco Floral', 1), 2145668492: ('衬衫', 'White Silk', 1), 2150166012: ('帽子', 'Red', 0), 2151926390: ('T恤', 'White', 1), 2154063751: ('眼镜', 'Gray & Blue', 0), 2155079389: ('牛仔裤', 'Light Faded Black', 2), 2159816328: ('头盔', 'White & Red', 0), 2161576667: ('T恤', 'Moss Green', 1), 2165104125: ('上衣', 'Black', 1), 2165300286: ('帽子', 'Dusty Blue', 0), 2166810944: ('短裤', 'Leafy Camo', 2), 2167441003: ('衬衫', 'Burgundy', 1), 2167672096: ('T恤', 'Black', 1), 2168599996: ('眼镜', 'Olive & Orange', 0), 2169425722: ('衬衫', 'Red, White & Blue Plaid', 1), 2169836017: ('T恤', 'Faded Black', 1), 2173637844: ('眼镜', 'Sandstone & Brown', 0), 2174838126: ('上衣', 'Gray Knife Graphic', 1), 2176146403: ('眼镜', 'Red Tortoiseshell & Olive', 0), 2177080857: ('上衣', 'Burgundy', 1), 2177383351: ('牛仔裤', 'Raw Indigo', 2), 2178970328: ('衬衫', 'Olive Linen', 1), 2180091117: ('连帽衫', 'Cream', 1), 2181841412: ('长裤', 'Dark Blue', 2), 2184138783: ('T恤', 'Taupe', 1), 2184146561: ('西装外套', 'Black Pinstripe', 1), 2184791905: ('T恤', 'Aqua', 1), 2185037333: ('T恤', 'Bright Teal', 1), 2185490503: ('短裤', 'Navy Linen', 2), 2186422006: ('T恤', 'Sandstone', 1), 2196172593: ('短裤', 'White', 2), 2196541737: ('衬衫', 'Anthracite Snakeskin', 1), 2196590946: ('长裤', 'Black & Aquamarine', 2), 2198161974: ('眼镜', 'Red & Black', 0), 2198677728: ('帽子', 'Taupe Snakeskin', 0), 2201485697: ('衬衫', 'White & Embroidered Stripes', 1), 2201874881: ('连帽衫', 'Coral', 1), 2202714494: ('牛仔裤', 'Cream', 2), 2203978846: ('牛仔裤', 'Medium Sand Wash', 2), 2204343792: ('T恤', 'Light Gray Heather Melange', 1), 2204570570: ('帽子', 'Ginger', 0), 2206621330: ('长裤', 'Midnight Blue', 2), 2206998961: ('帽子', 'Black & Reflective Logo', 0), 2208928932: ('T恤', 'Stained Yellow', 1), 2209306900: ('夹克', 'Dark Blue & Cinnamon', 1), 2209527811: ('T恤', 'Cream', 1), 2210698571: ('帽子', 'Emerald Green', 0), 2212620043: ('长裤', 'Vibrant Red & Black Stripe', 2), 2214939712: ('上衣', 'White US Flag', 1), 2215594156: ('裙子', 'Dark Faded Black', 2), 2223012599: ('上衣', 'Black', 1), 2225155507: ('T恤', 'Light Gray Heather Melange', 1), 2228085664: ('短裤', 'Forest Green Tiled', 2), 2230222475: ('长裤', 'White Linen', 2), 2236242628: ('衬衫', 'Black & Gray Floral', 1), 2236756164: ('牛仔裤', 'Light Indigo Acid Wash', 2), 2237508662: ('头盔', 'White Gloss', 0), 2242882310: ('T恤', 'Apricot', 1), 2244863877: ('衬衫', 'Ivory & Olive', 1), 2245210118: ('头盔', 'Pearlescent White', 0), 2248709706: ('T恤', 'Black Heather Melange', 1), 2248753665: ('上衣', 'Black', 1), 2249932241: ('T恤', 'Stained White', 1), 2253590326: ('长裤', 'Cinnamon Striped', 2), 2254624914: ('夹克', 'Navy, White & Red Bands', 1), 2257065862: ('连帽衫', 'White Heather Melange', 1), 2257444219: ('衬衫', 'Leopard Print', 1), 2259676177: ('连衣裙', 'Vibrant Blue Sequin', 1), 2260516792: ('上衣', 'Blue', 1), 2261580842: ('帽子', 'Taupe Snakeskin', 0), 2265024273: ('眼镜', 'Silver & Brown', 0), 2265295916: ('帽子', 'Black & Gold Logo', 0), 2268940194: ('牛仔裤', 'Light Sand Wash', 2), 2269256530: ('帽子', 'Black & White', 0), 2270380261: ('上衣', 'Light Gray Heather Melange', 1), 2271337032: ('衬衫', 'Brown & Beige Plaid', 1), 2272010432: ('上衣', 'Brown', 1), 2272907755: ('眼镜', 'Green & Reflective Blue', 0), 2273882066: ('T恤', 'Black & Neon', 1), 2275965195: ('T恤', 'Vibrant Blue', 1), 2279468914: ('短裤', 'Black', 2), 2282795366: ('帽子', 'White & Black', 0), 2283140180: ('短裤', 'Cool Blue', 2), 2284614292: ('上衣', 'Sandstone', 1), 2285440317: ('眼镜', 'Rhinestone & Black', 0), 2286454569: ('眼镜', 'Yellow & Black', 0), 2294494563: ('面罩', 'Black & White Spikes', 0), 2294550201: ('连衣裙', 'Plum Lace', 1), 2296012846: ('面罩', 'Peach Beige', 0), 2296261688: ('上衣', 'Storm Gray', 1), 2297443929: ('短裤', 'Black', 2), 2298478928: ('裙子', 'Blue Plaid', 2), 2298953623: ('T恤', 'Ivory', 1), 2302801594: ('T恤', 'Port Red', 1), 2306225205: ('帽子', 'Black', 0), 2307203628: ('帽子', 'Forest Green & Ivory', 0), 2307720121: ('牛仔裤', 'Medium Faded Black', 2), 2308788904: ('T恤', 'Light Gray Heather Melange', 1), 2312368558: ('短裤', 'Light Gray Heather Melange', 2), 2314729283: ('帽子', 'Natural with Maroon Band', 0), 2319252881: ('上衣', 'White Heather Melange', 1), 2319386009: ('短裤', 'Brown Viscose', 2), 2320712851: ('上衣', 'Grass Green', 1), 2321283830: ('上衣', 'Light Gray Heather Melange', 1), 2321547098: ('帽子', 'Red & White', 0), 2322870895: ('T恤', 'Chocolate & Yellow', 1), 2323884287: ('帽子', 'Black', 0), 2323967973: ('上衣', 'Black & Red', 1), 2324431371: ('衬衫', 'Off-White & Blue', 1), 2324554168: ('衬衫', 'Gray, Brown & Pink Plaid', 1), 2324903414: ('牛仔裤', 'Raw Indigo', 2), 2330207009: ('T恤', 'Stained Gray Heather Melange', 1), 2330438067: ('T恤', 'Light Pink', 1), 2333009255: ('牛仔裤', 'Dark Faded Indigo', 2), 2334963834: ('T恤', 'Golden Yellow', 1), 2335590900: ('T恤', 'Faded Black', 1), 2337175407: ('短裤', 'Blue Horizontal Stripes', 2), 2337817132: ('短裤', 'White Hunting Camo', 2), 2337876072: ('眼镜', 'Clear Orange & Blue', 0), 2339276024: ('T恤', 'Stained Cool Blue', 1), 2340497698: ('上衣', 'Black', 1), 2340631723: ('连帽衫', 'Golden Yellow', 1), 2340632688: ('T恤', 'Faded Black Fluoro', 1), 2340887616: ('T恤', 'Light Gray Heather Melange', 1), 2342398801: ('上衣', 'White', 1), 2343522647: ('裙子', 'Black & White Striped', 2), 2343639464: ('夹克', 'Blue Pinstripe', 1), 2343940162: ('长裤', 'Soft Blue & Navy', 2), 2348229799: ('T恤', 'White & Blue', 1), 2350937875: ('长裤', 'Black Space Dye Melange', 2), 2351419734: ('毛衣', 'White', 1), 2352146868: ('连衣裙', 'Light Gray Heather Melange', 1), 2353838437: ('牛仔裤', 'Dark Faded Black', 2), 2363809808: ('T恤', 'Charcoal', 1), 2365512227: ('毛衣', 'Soft Blue', 1), 2367355269: ('T恤', 'Stained Cream', 1), 2368716021: ('帽子', 'White', 0), 2369870432: ('牛仔裤', 'Faded Dark Indigo', 2), 2371581640: ('帽子', 'Sandstone Digital Camo', 0), 2372230031: ('裙子', 'Green Acid Wash', 2), 2375593951: ('衬衫', 'Black & Beige Plaid', 1), 2376082940: ('T恤', 'Light Blue', 1), 2376091829: ('衬衫', 'Black & Gold Chain Print', 1), 2376374294: ('连衣裙', 'Neon Orange Lace', 1), 2381070741: ('眼镜', 'Tortoiseshell & Brown', 0), 2381864870: ('帽子', 'Faded Red', 0), 2384641720: ('牛仔裤', 'Dark Faded Black', 2), 2386718777: ('夹克', 'Teal & Orange Brushstroke', 1), 2387978983: ('T恤', 'Leopard Print', 1), 2388909799: ('连帽衫', 'Dark Brown', 1), 2390067342: ('短裤', 'Cream Linen', 2), 2391834687: ('上衣', 'Aquamarine Rhinestone', 1), 2392226969: ('上衣', 'White', 1), 2393048288: ('T恤', 'Light Gray Heather Melange', 1), 2393412117: ('上衣', 'Gray Moss Fish Camo', 1), 2393602594: ('眼镜', 'Yellow & Black', 0), 2393724761: ('上衣', 'White Heather Melange & Navy', 1), 2395014992: ('T恤', 'Black', 1), 2395573782: ('牛仔裤', 'Green Acid Wash', 2), 2395714415: ('面罩', 'Metallic Stars', 0), 2397276588: ('帽子', 'Sand with Brown Band', 0), 2400004240: ('连帽衫', 'White Heather Melange', 1), 2401179437: ('长裤', 'Light Brown', 2), 2402561257: ('上衣', 'Stained White Heather Melange', 1), 2402673666: ('夹克', 'Light Sand Wash', 1), 2404510989: ('牛仔裤', 'Light Gray Wash', 2), 2404755811: ('T恤', 'White', 1), 2406801544: ('T恤', 'White', 1), 2406948377: ('连帽衫', 'Chocolate', 1), 2413243957: ('衬衫', 'Blue Ombré', 1), 2416713559: ('连帽衫', 'Bright Teal', 1), 2421217914: ('长裤', 'Olive', 2), 2425948457: ('上衣', 'Black', 1), 2433082588: ('夹克', 'Black Suede', 1), 2435888248: ('短裤', 'Blue & Orange', 2), 2436776299: ('短裤', 'Orange Gator Print', 2), 2437327647: ('T恤', 'Light Yellow', 1), 2439473125: ('T恤', 'Black', 1), 2439937510: ('连衣裙', 'Green Tartan Plaid', 1), 2440507455: ('T恤', 'Stained White', 1), 2441709755: ('长裤', 'Black', 2), 2443658689: ('牛仔裤', 'Raw Indigo', 2), 2447777616: ('长裤', 'Black', 2), 2450141654: ('帽子', 'Red & White', 0), 2451184989: ('T恤', 'White', 1), 2453686334: ('短裤', 'Aqua Fish Scale Print', 2), 2454034053: ('上衣', 'White', 1), 2454842297: ('帽子', 'Purple', 0), 2456059327: ('帽子', 'Coral & White', 0), 2458011246: ('T恤', 'Faded White', 1), 2459807123: ('帽子', 'Cherry Red', 0), 2462990308: ('上衣', 'Cream', 1), 2463894819: ('眼镜', 'Neon Green Refractive', 0), 2467949161: ('上衣', 'Orange', 1), 2467951594: ('衬衫', 'Gray Moss', 1), 2475481933: ('上衣', 'White & Black Striped', 1), 2476914316: ('T恤', 'Off-White', 1), 2478607275: ('T恤', 'Light Yellow', 1), 2478892569: ('眼镜', 'Black', 0), 2481807046: ('牛仔裤', 'Stained Sand Wash', 2), 2482118925: ('T恤', 'Black', 1), 2482889182: ('帽子', 'Light Blue', 0), 2483462942: ('衬衫', 'Aquamarine Paisley Print', 1), 2485589331: ('短裤', 'Classic Blue', 2), 2486645415: ('T恤', 'Cream', 1), 2491378669: ('T恤', 'Teal', 1), 2493883514: ('裙子', 'Black & White Stripe', 2), 2494510636: ('帽子', 'Leafy Camo & White', 0), 2496969333: ('牛仔裤', 'Light Faded Indigo', 2), 2497482694: ('短裤', 'Icy Blue', 2), 2498134400: ('上衣', 'Bright Green', 1), 2500558241: ('头盔', 'White & Black', 0), 2501491090: ('西装外套', 'Black', 1), 2501548233: ('帽子', 'Earthy Green Linen', 0), 2503470747: ('眼镜', 'Light Blue-Hot Pink Ombré', 0), 2504215367: ('T恤', 'Black', 1), 2504263424: ('帽子', 'Earthy Camo', 0), 2504407245: ('帽子', 'White', 0), 2506056106: ('牛仔裤', 'Faded Cocoa', 2), 2511265601: ('长裤', 'Ivory & Red Stripe', 2), 2514559925: ('长裤', 'Gray Moss & White', 2), 2517296482: ('衬衫', 'Red & Gray Grid Checked', 1), 2518125541: ('短裤', 'Black US Flag', 2), 2518707645: ('眼镜', 'Silver & Black', 0), 2524792453: ('衬衫', 'Light Pink', 1), 2525485350: ('衬衫', 'Cream Linen', 1), 2528550672: ('牛仔裤', 'Black Sequin', 2), 2529833852: ('面罩', 'Putty', 0), 2530084963: ('上衣', 'Black & White Diagonal Striped', 1), 2535420170: ('眼镜', 'Red & Black', 0), 2536048087: ('长裤', 'Black Pinstripe', 2), 2536790557: ('上衣', 'Faded Black Heather Melange', 1), 2537304198: ('眼镜', 'Black', 0), 2539360210: ('上衣', 'Red Gothic Script', 1), 2541426324: ('T恤', 'Black', 1), 2545064889: ('牛仔裤', 'Light Faded Indigo & Silver', 2), 2546071331: ('衬衫', 'Faded Red & Black', 1), 2547110003: ('牛仔裤', 'Medium Sand Wash', 2), 2548246287: ('上衣', 'White', 1), 2549015068: ('上衣', 'Black', 1), 2550317932: ('夹克', 'Cow Print', 1), 2551776974: ('短裤', 'Soft Blue Seersucker', 2), 2552094651: ('长裤', 'Blue Striped', 2), 2552237638: ('短裤', 'Dusty Blue', 2), 2555636190: ('长裤', 'Sage Gray', 2), 2556532898: ('上衣', 'Black', 1), 2560825723: ('连帽衫', 'Lilac', 1), 2567152266: ('牛仔裤', 'Indigo Pinstripe', 2), 2567566663: ('帽子', 'Black & Pink', 0), 2568424736: ('T恤', 'Black', 1), 2568838635: ('T恤', 'Faded White Heather Melange', 1), 2569246625: ('T恤', 'Gray & Pink-Orange Ombré', 1), 2570802575: ('上衣', 'Gray & Black', 1), 2575499055: ('牛仔裤', 'Light Bleach Wash', 2), 2575781727: ('夹克', 'Black Overdye', 1), 2576875929: ('牛仔裤', 'Medium Faded Indigo', 2), 2577320781: ('西装外套', 'Black Sequin', 1), 2577774721: ('T恤', 'Light Gray Heather Melange', 1), 2577953813: ('裙子', 'Blossom Pink', 2), 2578108685: ('面罩', 'Cracked Earth', 0), 2579054283: ('T恤', 'White', 1), 2580535001: ('帽子', 'Beige', 0), 2583719417: ('裙子', 'Black', 2), 2585740076: ('夹克', 'Dark Faded Black', 1), 2594815017: ('T恤', 'Black', 1), 2598076571: ('T恤', 'Gray Moss', 1), 2599134194: ('T恤', 'Light Gray Heather Melange', 1), 2599502139: ('T恤', 'Ocean Blue', 1), 2601867919: ('短裤', 'Green, Gray & Brown Camo', 2), 2602120527: ('眼镜', 'Ecru & Pink', 0), 2604312340: ('牛仔裤', 'Cream', 2), 2605914617: ('帽子', 'Light with Navy Band', 0), 2610087610: ('眼镜', 'Bronze & Blue', 0), 2612722475: ('帽子', 'Black', 0), 2613101647: ('帽子', 'Light Teal & Yellow Mesh', 0), 2614837812: ('短裤', 'Light Bleach Wash', 2), 2618102032: ('帽子', 'Dark Blue & Lime', 0), 2618140523: ('裙子', 'Gray Olive Plaid', 2), 2621403628: ('夹克', 'Black Distressed Leather', 1), 2621997949: ('夹克', 'Black', 1), 2622032438: ('眼镜', 'Tortoiseshell & Brown', 0), 2624233583: ('T恤', 'Light Blue', 1), 2626708041: ('T恤', 'Black', 1), 2628524191: ('长裤', 'Red & White', 2), 2629671862: ('上衣', 'Black', 1), 2631028314: ('衬衫', 'Black & White Plaid', 1), 2634574333: ('上衣', 'White', 1), 2635825778: ('长裤', 'Black & White', 2), 2639660347: ('衬衫', 'Black Satin', 1), 2639836064: ('长裤', 'Black', 2), 2640475115: ('长裤', 'Ivory', 2), 2641740225: ('T恤', 'Black', 1), 2642894752: ('T恤', 'Turquoise', 1), 2648529247: ('连帽衫', 'Black', 1), 2652637674: ('T恤', 'Black', 1), 2654373937: ('T恤', 'White', 1), 2655191198: ('夹克', 'Cedar', 1), 2655304648: ('连帽衫', 'Gray Hunting Camo', 1), 2655340867: ('T恤', 'Midnight Blue & Muted Blue', 1), 2656034276: ('帽子', 'Gray Space Dye & White', 0), 2656079091: ('T恤', 'Stained Faded Terracotta', 1), 2656600382: ('帽子', 'Black & Red', 0), 2657546677: ('头盔', 'Space Gray', 0), 2659089049: ('衬衫', 'Cream', 1), 2663310203: ('T恤', 'Black', 1), 2663646652: ('眼镜', 'Black & Green', 0), 2667693721: ('T恤', 'Black', 1), 2668034022: ('长裤', 'Taupe Pinstripe', 2), 2668756640: ('西装外套', 'White', 1), 2670417346: ('衬衫', 'White', 1), 2671054879: ('夹克', 'Ivory & Black', 1), 2673409679: ('牛仔裤', 'Faded Indigo', 2), 2674491128: ('毛衣', 'Black', 1), 2674900887: ('T恤', 'Light Gray Heather Melange', 1), 2676012942: ('面罩', 'Yellow Smile', 0), 2680171299: ('短裤', 'Black', 2), 2687925543: ('牛仔裤', 'Medium Faded Indigo', 2), 2691489465: ('上衣', 'White', 1), 2693499522: ('衬衫', 'White Crochet & Blue Stripes', 1), 2693853114: ('T恤', 'Yellow', 1), 2696201334: ('T恤', 'Light Gray Heather Melange', 1), 2696610709: ('连帽衫', 'Sage Gray', 1), 2696970670: ('毛衣', 'Forest Green', 1), 2699740850: ('牛仔裤', 'Indigo', 2), 2701079544: ('上衣', 'Muted Brown', 1), 2702719583: ('帽子', 'Orange Graffiti Print', 0), 2705056737: ('T恤', 'Ivory', 1), 2706348575: ('眼镜', 'Silver & Brown', 0), 2707327716: ('T恤', 'Light Gray Heather Melange', 1), 2707485249: ('长裤', 'Black Botanical', 2), 2708672316: ('头盔', 'Matte Black', 0), 2709144890: ('夹克', 'Dark Faded Indigo', 1), 2710179493: ('T恤', 'Faded Black', 1), 2714425825: ('衬衫', 'Forest Green', 1), 2715191008: ('帽子', 'White & Black', 0), 2715781061: ('T恤', 'Port Red', 1), 2716177689: ('连衣裙', 'Black-Gray Slanted Checkered', 1), 2716560788: ('夹克', 'Medium Bleach Wash', 1), 2718602790: ('夹克', 'Red & White', 1), 2722863563: ('眼镜', 'Black & Yellow', 0), 2726015798: ('牛仔裤', 'Light Stonewash', 2), 2726718546: ('T恤', 'Light Yellow', 1), 2729012152: ('帽子', 'Light Teal', 0), 2729489173: ('帽子', 'Faded Blue', 0), 2731468620: ('头盔', 'Black', 0), 2733085369: ('T恤', 'Stained Faded Gray', 1), 2736788073: ('牛仔裤', 'Light Faded Black', 2), 2741757382: ('短裤', 'Green Gator Print', 2), 2744925162: ('长裤', 'Black', 2), 2745653402: ('T恤', 'Aquamarine', 1), 2748342740: ('上衣', 'Black', 1), 2749673408: ('上衣', 'Classic Blue', 1), 2750665405: ('T恤', 'Black', 1), 2751093769: ('上衣', 'Red', 1), 2752753554: ('眼镜', 'Gold & Red', 0), 2753076687: ('长裤', 'Black Space Dye Melange', 2), 2753893130: ('裙子', 'Black', 2), 2754938617: ('眼镜', 'Neon Orange Ombré', 0), 2762457720: ('T恤', 'White', 1), 2765035751: ('牛仔裤', 'Indigo', 2), 2765952893: ('衬衫', 'Ivory Swirl', 1), 2766266267: ('面罩', 'Cracked Earth', 0), 2771170267: ('帽子', 'Fern Green & White', 0), 2771694087: ('T恤', 'Light Gray Heather Melange', 1), 2773010370: ('连衣裙', 'Black Lace', 1), 2774182075: ('短裤', 'Gray Pinstripe', 2), 2777248264: ('面罩', 'Light Blue', 0), 2779528443: ('牛仔裤', 'Medium Faded Indigo', 2), 2781249472: ('上衣', 'White & Red Striped', 1), 2781744743: ('眼镜', 'Pink & Black', 0), 2783617649: ('短裤', 'White Nylon', 2), 2785013329: ('T恤', 'Black', 1), 2785106412: ('T恤', 'Midnight Blue', 1), 2785791523: ('上衣', 'Fuchsia Glitter', 1), 2790800196: ('帽子', 'Brown Woven', 0), 2790855333: ('帽子', 'Hot Pink & Aqua', 0), 2790874077: ('帽子', 'Black & White', 0), 2793034829: ('帽子', 'Violet & Yellow', 0), 2793853954: ('眼镜', 'Silver & Green', 0), 2793941281: ('帽子', 'Earthy Camo', 0), 2794841591: ('眼镜', 'Silver & Purple', 0), 2799368550: ('上衣', 'Faded Sand', 1), 2800040655: ('短裤', 'Burgundy', 2), 2800613776: ('上衣', 'Faded Red', 1), 2800960440: ('长裤', 'Dark Blue Linen', 2), 2801873703: ('短裤', 'Beige & Black Striped', 2), 2802118946: ('上衣', 'Black & White Suede', 1), 2802302318: ('牛仔裤', 'Black Leather', 2), 2803842653: ('帽子', 'Black', 0), 2812819581: ('短裤', 'Navy Disheveled', 2), 2816052683: ('T恤', 'Light Yellow', 1), 2816827116: ('帽子', 'Neon Red & White', 0), 2818688191: ('眼镜', 'Red & Smoky Lens', 0), 2818889019: ('T恤', 'White', 1), 2819634872: ('连帽衫', 'Off-White', 1), 2825252248: ('帽子', 'Black & White Checkered', 0), 2825422036: ('长裤', 'Black Pinstripe', 2), 2830292743: ('牛仔裤', 'Medium Sand Wash', 2), 2830737874: ('衬衫', 'White & Embroidered Stripes', 1), 2831878273: ('牛仔裤', 'Faded Chocolate', 2), 2832283392: ('T恤', 'Bright Teal', 1), 2836192613: ('短裤', 'White, Cyan & Orange', 2), 2836255032: ('眼镜', 'Black & Green', 0), 2836487090: ('T恤', 'White', 1), 2838387861: ('T恤', 'Orange', 1), 2839110151: ('眼镜', 'Silver & Gray', 0), 2845471451: ('T恤', 'Light Blue', 1), 2846616075: ('上衣', 'White Broderie', 1), 2846624763: ('眼镜', 'Clear Teal & Brown', 0), 2846781282: ('帽子', 'Faded Black', 0), 2848416986: ('T恤', 'Yellow', 1), 2849380193: ('帽子', 'Cornflower Blue & White', 0), 2850999080: ('眼镜', 'Orange', 0), 2851059226: ('上衣', 'White', 1), 2852348116: ('帽子', 'Black', 0), 2855165290: ('连帽衫', 'Dark Brown', 1), 2856443641: ('连帽衫', 'Forest Green', 1), 2856555484: ('眼镜', 'Black', 0), 2856675313: ('夹克', 'Indigo Checkered', 1), 2858244746: ('短裤', 'Gray & Fuchsia', 2), 2860050912: ('眼镜', 'White & Blue', 0), 2860826531: ('帽子', 'Coral & White', 0), 2864168356: ('连帽衫', 'Muted Brown', 1), 2864798960: ('帽子', 'Faded Red', 0), 2866352269: ('连帽衫', 'Light Blue', 1), 2869521954: ('西装外套', 'Chartreuse', 1), 2872352264: ('衬衫', 'Rust Red & Beige', 1), 2874276661: ('短裤', 'Black & White', 2), 2878769484: ('眼镜', 'Vibrant Blue', 0), 2878789228: ('连帽衫', 'Black', 1), 2881588124: ('T恤', 'White', 1), 2884620852: ('上衣', 'Cream & Black Polka Dot', 1), 2886076704: ('帽子', 'Red & Navy', 0), 2886485130: ('西装外套', 'Pale Blue Linen', 1), 2889839375: ('T恤', 'Faded Maroon', 1), 2890590083: ('夹克', 'Medium Sand Wash', 1), 2891470325: ('T恤', 'Stained White Heather Melange', 1), 2891694073: ('帽子', 'Black, White & Pink', 0), 2891737776: ('面罩', 'Weathered Red', 0), 2893403162: ('裙子', 'Fuchsia Glitter', 2), 2895717398: ('T恤', 'Faded Black', 1), 2897139389: ('夹克', 'Green Duck Camo', 1), 2897454070: ('衬衫', 'Teal Tropical Leaf Print', 1), 2897961604: ('连帽衫', 'Ivory', 1), 2898016276: ('帽子', 'Navy', 0), 2902987955: ('眼镜', 'Magenta & Black', 0), 2906393770: ('上衣', 'Light Gray Heather Melange', 1), 2908847340: ('长裤', 'Light Gray Heather Melange', 2), 2911610894: ('衬衫', 'Ivory & Brown Striped Edge', 1), 2912026561: ('T恤', 'Faded Blue', 1), 2912992916: ('帽子', 'Brown with Blue & Red Band', 0), 2913849553: ('衬衫', 'Soft Green Desert Island', 1), 2914839232: ('T恤', 'Faded Red', 1), 2919761508: ('T恤', 'Gray Heather Melange', 1), 2921753299: ('衬衫', 'Warm Taupe', 1), 2922456910: ('夹克', 'Black & White', 1), 2925251282: ('T恤', 'Light Gray Heather Melange', 1), 2925378562: ('长裤', 'White & Black', 2), 2925565745: ('眼镜', 'Black & Blue', 0), 2925601015: ('上衣', 'Leopard Print', 1), 2925617129: ('T恤', 'Worn White', 1), 2925721409: ('上衣', 'White Heather Melange', 1), 2926470514: ('T恤', 'White', 1), 2928067704: ('眼镜', 'Silver & Blue', 0), 2928890857: ('上衣', 'Baby Blue & Ocean Blue', 1), 2929852260: ('T恤', 'Aqua & Large Pink Logo', 1), 2930290421: ('眼镜', 'Stone & Brown', 0), 2931070336: ('牛仔裤', 'Medium Sand Wash', 2), 2932168947: ('眼镜', 'Clear Tan & Brown', 0), 2932824761: ('帽子', 'Dark Blue & White', 0), 2934271560: ('帽子', 'Stone', 0), 2934787313: ('衬衫', 'Icy Blue Satin', 1), 2936206723: ('眼镜', 'Aqua & Black', 0), 2936627362: ('长裤', 'Lilac', 2), 2936668625: ('短裤', 'Magenta-Teal Ombré', 2), 2936881734: ('短裤', 'Black', 2), 2937880747: ('牛仔裤', 'Medium Sand Wash', 2), 2938621867: ('短裤', 'Leopard Print', 2), 2939661345: ('T恤', 'Muted Brown', 1), 2941921007: ('长裤', 'White', 2), 2942075497: ('T恤', 'Sandstone', 1), 2942593009: ('T恤', 'Classic Blue', 1), 2947104292: ('长裤', 'Gray Camo', 2), 2947691861: ('T恤', 'Faded Black Fluro', 1), 2949894219: ('短裤', 'Iron Gray', 2), 2951488198: ('T恤', 'White', 1), 2953182640: ('连帽衫', 'Light Gray Heather Melange', 1), 2954598312: ('衬衫', 'Russet Viscose', 1), 2955681986: ('T恤', 'Black', 1), 2956001943: ('长裤', 'Black', 2), 2957782288: ('T恤', 'Light Blue Striped', 1), 2958356835: ('眼镜', 'Aqua & Black', 0), 2958697793: ('帽子', 'Coral & White', 0), 2959114985: ('T恤', 'Light Gray Heather Melange', 1), 2959420558: ('T恤', 'Black', 1), 2959681798: ('眼镜', 'Clear & Purple', 0), 2960005102: ('夹克', 'Midnight Blue & White', 1), 2963402236: ('T恤', 'Ivory & Cranberry', 1), 2964533423: ('牛仔裤', 'Light Sand Wash', 2), 2965025778: ('夹克', 'Red & White', 1), 2965609387: ('长裤', 'Khaki', 2), 2967807418: ('短裤', 'White Heather Melange', 2), 2972793314: ('眼镜', 'Pale Gold & Pink', 0), 2973447108: ('连衣裙', 'Dark Teal', 1), 2976730101: ('上衣', 'White Heather Melange', 1), 2979016714: ('T恤', 'Stained Coastal Blue', 1), 2979711066: ('短裤', 'Lilac', 2), 2982107847: ('上衣', 'Burgundy', 1), 2987762362: ('眼镜', 'Blue Ombré', 0), 2987852301: ('上衣', 'Black', 1), 2988558753: ('T恤', 'Black', 1), 2990859142: ('T恤', 'Stained Icy Blue', 1), 2991981268: ('帽子', 'Light Faded Indigo', 0), 2993825041: ('毛衣', 'White Heather Melange', 1), 2994006667: ('牛仔裤', 'Medium Sand Wash', 2), 2997749637: ('长裤', 'Light Yellow', 2), 2999461229: ('牛仔裤', 'Light Faded Indigo', 2), 2999990315: ('眼镜', 'Orange Speckled & Black', 0), 3000939392: ('衬衫', 'Tiger Print', 1), 3003755033: ('T恤', 'Vibrant Blue', 1), 3004726396: ('衬衫', 'Pale Blue', 1), 3010599959: ('眼镜', 'Tortoiseshell & Navy', 0), 3011686853: ('裙子', 'Anthracite Snakeskin', 2), 3013330237: ('短裤', 'Red Gothic Script', 2), 3015341557: ('上衣', 'Light Gray Heather Melange', 1), 3016765919: ('夹克', 'Black Distressed Leather', 1), 3017246365: ('短裤', 'Blue Gator Print', 2), 3017879565: ('衬衫', 'Vibrant Floral Print', 1), 3018721605: ('T恤', 'Muted Sage', 1), 3020738576: ('上衣', 'Pale Blue', 1), 3021798265: ('上衣', 'Leopard Print', 1), 3024520761: ('连帽衫', 'Burgundy', 1), 3026711365: ('连帽衫', 'Light Gray Heather Melange', 1), 3033036513: ('T恤', 'Stained White', 1), 3033454829: ('裙子', 'Midnight Blue Pinstripe', 2), 3037597124: ('T恤', 'Aquamarine', 1), 3041603828: ('夹克', 'Stained Moss Green Camo', 1), 3043077518: ('眼镜', 'Mint & Black', 0), 3043114778: ('上衣', 'Chartreuse', 1), 3048109618: ('T恤', 'Ruby Red', 1), 3052461184: ('牛仔裤', 'Light Faded Indigo', 2), 3054827843: ('裙子', 'Black', 2), 3055954532: ('T恤', 'Burgundy', 1), 3059905018: ('T恤', 'Deep Gray', 1), 3061705260: ('连衣裙', 'Multicolor Abstract', 1), 3067569879: ('T恤', 'Black', 1), 3068017125: ('牛仔裤', 'Dark Faded Indigo', 2), 3069238151: ('帽子', 'Gray Moss Camo', 0), 3069532012: ('帽子', 'Black', 0), 3069836565: ('帽子', 'Grass Green & White', 0), 3071858771: ('西装外套', 'Black & Gold Jacquard', 1), 3073747096: ('短裤', 'Black', 2), 3075086243: ('T恤', 'Gray Space Dye Melange', 1), 3075321138: ('眼镜', 'Clear & Purple', 0), 3084465266: ('帽子', 'Brown Leather', 0), 3085171641: ('衬衫', 'Medium Bleach Wash', 1), 3087029950: ('眼镜', 'Black & Pink-Orange', 0), 3088298972: ('帽子', 'Moss Green Camo', 0), 3088732165: ('西装外套', 'Red', 1), 3089495993: ('帽子', 'Black', 0), 3089996925: ('衬衫', 'Ruby Red', 1), 3093272336: ('帽子', 'Dollar Bills Print', 0), 3093955103: ('T恤', 'Yellow', 1), 3096826438: ('上衣', 'Mink Knife Graphic', 1), 3101082666: ('夹克', 'Chestnut', 1), 3101686776: ('T恤', 'White Heather Melange', 1), 3105673600: ('长裤', 'Cream & Green Stripes', 2), 3107073298: ('帽子', 'Charcoal & White', 0), 3107396884: ('面罩', 'White & Black Geometric', 0), 3115217529: ('眼镜', 'Brown', 0), 3118227194: ('西装外套', 'Cream & Brown Pinstripe', 1), 3120839591: ('衬衫', 'White & Gray Striped', 1), 3122474378: ('衬衫', 'Warm Brown Satin', 1), 3125324668: ('牛仔裤', 'Faded Sand Wash', 2), 3125607310: ('眼镜', 'Silver & Black', 0), 3132553364: ('T恤', 'Worn White', 1), 3133168834: ('帽子', 'White & Red', 0), 3134288081: ('裙子', 'Warm Brown Glitter', 2), 3134306093: ('T恤', 'Bright Yellow', 1), 3135316360: ('面罩', 'Navy & Green Tiger Camo', 0), 3139700739: ('衬衫', 'Teal Palms', 1), 3140698796: ('眼镜', 'Tortoiseshell & Brown', 0), 3141935102: ('上衣', 'Muted Blue', 1), 3142728499: ('T恤', 'Navy, Red & Yellow', 1), 3143020368: ('眼镜', 'Clear Red & Brown', 0), 3143295576: ('短裤', 'Cream', 2), 3152067795: ('T恤', 'White', 1), 3153018053: ('夹克', 'Medium Faded Black', 1), 3153649551: ('T恤', 'Burgundy', 1), 3160854449: ('短裤', 'Blue Floral Line', 2), 3161566595: ('牛仔裤', 'Medium Sand Wash', 2), 3161843714: ('衬衫', 'Black', 1), 3163022542: ('短裤', 'Black Linen', 2), 3165789316: ('上衣', 'Black Mono', 1), 3166743475: ('上衣', 'White', 1), 3167544972: ('衬衫', 'Off-White & Gray', 1), 3167988292: ('T恤', 'Classic Blue', 1), 3168323079: ('头盔', 'Matte Green', 0), 3170427430: ('连帽衫', 'Black Space Dye Melange', 1), 3172076082: ('夹克', 'Medium Faded Indigo', 1), 3172349084: ('眼镜', 'Black & Gold', 0), 3174873504: ('眼镜', 'Gold & Yellow', 0), 3177144873: ('眼镜', 'Platinum & Blue-Green', 0), 3177325934: ('面罩', 'Black & White', 0), 3181217200: ('连帽衫', 'Light Gray Heather Melange', 1), 3186100633: ('帽子', 'Dark Blue & Yellow', 0), 3187783207: ('长裤', 'Pewter Pinstripe', 2), 3188021378: ('帽子', 'Earthy Green', 0), 3188378740: ('衬衫', 'Aquamarine Paisley Print', 1), 3192521111: ('帽子', 'Ecru', 0), 3197489758: ('夹克', 'Red', 1), 3198470353: ('衬衫', 'Dark Green & Orange Plaid', 1), 3201681876: ('牛仔裤', 'Raw Indigo', 2), 3202741657: ('T恤', 'Pink Striped', 1), 3205423693: ('短裤', 'Blue', 2), 3207150131: ('帽子', 'Olive Camo', 0), 3210123102: ('帽子', 'Dark Blue & White', 0), 3211338052: ('牛仔裤', 'Medium Faded Indigo', 2), 3212745080: ('上衣', 'White', 1), 3214203237: ('短裤', 'White Crochet & Blue Stripes', 2), 3219320818: ('T恤', 'Pale Blue Abstract Scales', 1), 3220479887: ('T恤', 'Light Yellow', 1), 3226150058: ('短裤', 'Cyan Tiki Skull', 2), 3226209772: ('T恤', 'Light Pink', 1), 3228701434: ('短裤', 'Violet & Yellow', 2), 3229410264: ('眼镜', 'Clear Blue & Brown', 0), 3231530186: ('衬衫', 'White Lace', 1), 3231830990: ('眼镜', 'Orange & Gold', 0), 3232166380: ('牛仔裤', 'Indigo', 2), 3232719933: ('上衣', 'Cream Lettuce Edge', 1), 3235837387: ('衬衫', 'Navy Windowpane Plaid', 1), 3236302928: ('上衣', 'Teal', 1), 3236307956: ('T恤', 'Black & White', 1), 3236611507: ('T恤', 'Leafy Camo', 1), 3236763279: ('衬衫', 'Brown & Beige Plaid', 1), 3238454847: ('T恤', 'Light Gray Heather Melange', 1), 3239571607: ('头盔', 'Gray Gloss', 0), 3243756259: ('眼镜', 'Brown & Green', 0), 3243903745: ('帽子', 'Black & Orange', 0), 3245837438: ('T恤', 'Pale Blue', 1), 3248462670: ('西装外套', 'Ivory', 1), 3249366648: ('上衣', 'Gold Tiger Print', 1), 3252152283: ('短裤', 'Neon Pink', 2), 3252720133: ('帽子', 'Deep Blue', 0), 3253275455: ('帽子', 'Dark Slate', 0), 3260578680: ('眼镜', 'Clear Gray & Pink', 0), 3261592020: ('短裤', 'Midnight Blue', 2), 3263681624: ('牛仔裤', 'Dark Sand Wash', 2), 3263785584: ('T恤', 'Light Pink', 1), 3263932840: ('短裤', 'Black & Hot Pink', 2), 3267266125: ('牛仔裤', 'Black Overdye', 2), 3268218547: ('短裤', 'Medium Faded Indigo', 2), 3269678620: ('T恤', 'White Heather Melange', 1), 3270696293: ('眼镜', 'Platinum & Teal', 0), 3272597275: ('T恤', 'Worn White', 1), 3274445013: ('短裤', 'Gray Lightning Strike', 2), 3274875581: ('夹克', 'Light Gray Wash', 1), 3275190917: ('裙子', 'Silver Rhinestone', 2), 3276670738: ('帽子', 'Blue & Red', 0), 3277357729: ('T恤', 'Gray Melange, Navy & Yellow', 1), 3282326310: ('头盔', 'Black Fiberglass', 0), 3282457051: ('衬衫', 'Green Palms & Flowers', 1), 3283303858: ('连帽衫', 'Gray & White', 1), 3284381531: ('眼镜', 'Silver & Brown', 0), 3286985979: ('短裤', 'Baby Blue', 2), 3287249696: ('西装外套', 'Plum Jacquard', 1), 3287923670: ('长裤', 'Raspberry Striped', 2), 3294193710: ('T恤', 'White', 1), 3295586886: ('T恤', 'Deep Blue', 1), 3295620251: ('短裤', 'Orange-Teal Ombré', 2), 3300966948: ('眼镜', 'Brown & Olive', 0), 3306860005: ('T恤', 'Faded Blue', 1), 3307293644: ('T恤', 'Deep Green', 1), 3307474294: ('连衣裙', 'White', 1), 3308198480: ('夹克', 'Dark Faded Black', 1), 3308296578: ('帽子', 'Coastal Blue & White', 0), 3315162719: ('牛仔裤', 'Light Gray Wash', 2), 3316249105: ('眼镜', 'Black & Blue', 0), 3318270750: ('眼镜', 'Classic Blue & Smoky', 0), 3318766089: ('牛仔裤', 'Slate Gray', 2), 3321043986: ('面罩', 'White & Black Geometric', 0), 3321252950: ('T恤', 'White', 1), 3321318021: ('眼镜', 'Tortoiseshell & Brown', 0), 3322269985: ('T恤', 'Ocher', 1), 3322522369: ('短裤', 'Cinnamon Paisley Print', 2), 3324413243: ('长裤', 'Black Heather Melange', 2), 3324714267: ('帽子', 'Classic Blue & White', 0), 3328677766: ('T恤', 'Faded White', 1), 3329459953: ('连衣裙', 'Black Pinstripe', 1), 3331087974: ('连衣裙', 'Powder Blue', 1), 3334998364: ('连衣裙', 'Black Leather', 1), 3335596008: ('长裤', 'Cream & Brown Pinstripe', 2), 3338701431: ('裙子', 'Light Blue Glitter', 2), 3342244289: ('T恤', 'White', 1), 3347180113: ('面罩', 'Black & White Wires', 0), 3348201074: ('裙子', 'Steel Gray Plaid', 2), 3351287078: ('牛仔裤', 'Black Overdye', 2), 3351571275: ('裙子', 'Black & Pink Floral', 2), 3353173176: ('T恤', 'Faded Black', 1), 3354753548: ('西装外套', 'Walnut', 1), 3355424419: ('上衣', 'Black', 1), 3356356268: ('牛仔裤', 'Medium Bleach Wash', 2), 3358797613: ('帽子', 'Red, White & Navy', 0), 3360104457: ('长裤', 'Baby Blue', 2), 3361823654: ('T恤', 'Light Gray Heather Melange', 1), 3363806122: ('T恤', 'Stained Tangerine', 1), 3366572002: ('眼镜', 'Red & Black', 0), 3368132022: ('帽子', 'Stained Gray & Black', 0), 3370210807: ('上衣', 'Ivory Glitter', 1), 3370843763: ('长裤', 'Dark Red & White', 2), 3371369424: ('衬衫', 'Purple & Orange Camo', 1), 3374499319: ('帽子', 'Red', 0), 3377105477: ('帽子', 'Navy', 0), 3380633578: ('T恤', 'Pale Blue', 1), 3382117734: ('上衣', 'Black', 1), 3383851776: ('T恤', 'White', 1), 3384740745: ('夹克', 'Deep Red', 1), 3386581250: ('夹克', 'Black & Hot Pink', 1), 3386755884: ('衬衫', 'Dark Blue Viscose', 1), 3390490720: ('上衣', 'Black', 1), 3391080466: ('眼镜', 'Tortoiseshell & Brown', 0), 3392775004: ('夹克', 'Ecru', 1), 3398178666: ('帽子', 'White', 0), 3398665021: ('T恤', 'Midnight Blue', 1), 3398855700: ('短裤', 'Leopard Print', 2), 3399792745: ('上衣', 'Black & Gum', 1), 3402266287: ('上衣', 'Teal', 1), 3403269208: ('夹克', 'Forest Green', 1), 3403371209: ('T恤', 'Muted Blue', 1), 3405477181: ('长裤', 'Rich Olive & White', 2), 3407319432: ('帽子', 'Classic Blue', 0), 3410396423: ('衬衫', 'Light Sand Wash', 1), 3411058406: ('帽子', 'Black', 0), 3411219628: ('连帽衫', 'White & Charcoal Text', 1), 3416121733: ('T恤', 'Black Diamanté', 1), 3418768367: ('短裤', 'Slate Gray', 2), 3423955081: ('衬衫', 'Blue & White Stripes', 1), 3425895572: ('夹克', 'Black', 1), 3426689415: ('连帽衫', 'Olive Camo', 1), 3426958271: ('帽子', 'Green, Red & Blue', 0), 3427549607: ('T恤', 'Faded Black', 1), 3432075316: ('夹克', 'Red & Ivory', 1), 3437549064: ('上衣', 'Chocolate Ditsy Print', 1), 3438795661: ('T恤', 'Off-White', 1), 3440160007: ('帽子', 'Deep Red', 0), 3440214572: ('短裤', 'Beige', 2), 3440772836: ('连帽衫', 'Emerald Green', 1), 3443979465: ('短裤', 'Black Crochet & White Stripes', 2), 3448714686: ('帽子', 'Light Gray Heather Melange', 0), 3450473134: ('牛仔裤', 'Dark Faded Black', 2), 3459820671: ('夹克', 'Dark Faded Black', 1), 3463418388: ('上衣', 'White & Gray', 1), 3463675681: ('上衣', 'Black', 1), 3467587444: ('短裤', 'Cyan & White', 2), 3470760068: ('夹克', 'Dark Faded Indigo', 1), 3471242829: ('眼镜', 'Gold & Clear', 0), 3471699459: ('眼镜', 'Tortoiseshell & Brown', 0), 3473580570: ('衬衫', 'Moss Green', 1), 3475032659: ('衬衫', 'Dusty Pink & Blue', 1), 3475189649: ('T恤', 'White', 1), 3475418017: ('T恤', 'White', 1), 3475656433: ('T恤', 'Light Gray Heather Melange', 1), 3476653304: ('T恤', 'Black Heather Melange', 1), 3478168700: ('短裤', 'Gray & Aquamarine', 2), 3479236673: ('眼镜', 'Chartreuse & Blue', 0), 3480112818: ('衬衫', 'Pale Blue & Gray Plaid', 1), 3481411913: ('夹克', 'Leopard Print', 1), 3482853376: ('牛仔裤', 'Light Faded Indigo', 2), 3484247015: ('帽子', 'Dark Blue & Lime', 0), 3485652438: ('眼镜', 'Red & Black', 0), 3488668812: ('眼镜', 'Walnut & Orange', 0), 3490512586: ('连衣裙', 'Newspaper Print', 1), 3492082388: ('眼镜', 'Black, Pink & Green Abstract', 0), 3493308604: ('帽子', 'Black', 0), 3493889794: ('T恤', 'Black', 1), 3499650393: ('牛仔裤', 'Medium Faded Indigo', 2), 3500524787: ('T恤', 'Black', 1), 3502640542: ('裙子', 'Fuchsia Rhinestone', 2), 3504202662: ('眼镜', 'Gray & Pink', 0), 3514705919: ('帽子', 'Gray', 0), 3514715828: ('T恤', 'White', 1), 3514889047: ('T恤', 'Light Gray Heather Melange', 1), 3515954391: ('眼镜', 'Clear Yellow & Blue', 0), 3520193986: ('连帽衫', 'Dark Blue', 1), 3522337527: ('短裤', 'White, Cyan & Orange', 2), 3523939735: ('帽子', 'Emerald Green', 0), 3525367411: ('上衣', 'Light Blue & Light Pink', 1), 3525486292: ('长裤', 'Gray & Lime Zebra Print', 2), 3526243755: ('T恤', 'Ivory', 1), 3526322836: ('T恤', 'Black', 1), 3526443274: ('夹克', 'Light Indigo Striped', 1), 3526855271: ('牛仔裤', 'Medium Faded Indigo', 2), 3528168422: ('裙子', 'Muted Brown Plaid', 2), 3535004543: ('T恤', 'Light Gray Heather Melange', 1), 3535442184: ('夹克', 'Light Beige', 1), 3536915385: ('上衣', 'Ivory, Teal & Yellow', 1), 3537192988: ('牛仔裤', 'Ecru', 2), 3539344202: ('长裤', 'Ivory & Black Stripes', 2), 3539484159: ('西装外套', 'Black', 1), 3541180462: ('连衣裙', 'Muted Brown Plaid', 1), 3541878239: ('T恤', 'White', 1), 3542301941: ('上衣', 'Black Botanical', 1), 3550121692: ('上衣', 'Dark Coral Lettuce Edge', 1), 3550197185: ('衬衫', 'Navy & Gray', 1), 3550935195: ('连衣裙', 'Burgundy', 1), 3553654505: ('牛仔裤', 'Light Bleach Wash', 2), 3556151086: ('帽子', 'Forest Green & Ivory', 0), 3556960976: ('眼镜', 'Yellow', 0), 3559536280: ('帽子', 'Deep Gray', 0), 3560917850: ('帽子', 'Black', 0), 3561705710: ('帽子', 'Bright Teal', 0), 3563332022: ('长裤', 'Light Gray Heather Melange', 2), 3567408486: ('衬衫', 'Baby Blue', 1), 3567909732: ('夹克', 'Black, White & Yellow', 1), 3568029995: ('眼镜', 'Gold & Blue', 0), 3570919961: ('T恤', 'Scarlet', 1), 3573418534: ('长裤', 'Dark Blue & Cinnamon', 2), 3577027332: ('夹克', 'Navy & Red Bands', 1), 3578461634: ('牛仔裤', 'Raw Indigo', 2), 3579395834: ('短裤', 'Light Teal Nautical', 2), 3583185060: ('眼镜', 'Silver & Clear', 0), 3587088353: ('T恤', 'White & Cyan', 1), 3589237357: ('眼镜', 'Light Blue-Hot Pink Ombré', 0), 3590321855: ('裙子', 'Gray Pinstripe', 2), 3595490113: ('上衣', 'Neon Orange', 1), 3596507669: ('T恤', 'White', 1), 3597921905: ('T恤', 'Black', 1), 3597952395: ('眼镜', 'Tortoiseshell & Blue', 0), 3599170059: ('T恤', 'White', 1), 3600375984: ('眼镜', 'Aqua & Black', 0), 3600792126: ('帽子', 'Black Mesh & Red Flames', 0), 3603048954: ('裙子', 'Burgundy & Faded Maroon Stripe', 2), 3604478107: ('夹克', 'Black & White', 1), 3607728432: ('上衣', 'Tiger Print', 1), 3608564396: ('短裤', 'Faded Navy', 2), 3611779729: ('长裤', 'Red', 2), 3612055239: ('短裤', 'Cedar', 2), 3613680250: ('帽子', 'Blue', 0), 3614243096: ('夹克', 'Black', 1), 3616002760: ('短裤', 'Classic Blue Nautical', 2), 3616154738: ('长裤', 'Rich Olive & White', 2), 3618575947: ('短裤', 'Red & White Stitching', 2), 3620224377: ('T恤', 'Faded Black', 1), 3620381133: ('上衣', 'Olive', 1), 3622052154: ('短裤', 'Black', 2), 3623428456: ('短裤', 'Chartreuse Lace', 2), 3627855765: ('眼镜', 'Red & Yellow', 0), 3629039879: ('T恤', 'Black, Booty Club Lover', 1), 3631181262: ('衬衫', 'Rich Olive', 1), 3633074972: ('牛仔裤', 'Black Overdye', 2), 3634474255: ('连衣裙', 'Red Satin Diamanté', 1), 3634732004: ('帽子', 'Black & White', 0), 3637523371: ('上衣', 'Ivory Glitter', 1), 3637553962: ('T恤', 'Faded Navy', 1), 3638400422: ('T恤', 'Light Gray Heather Melange', 1), 3639360029: ('帽子', 'Faded Red', 0), 3639710081: ('衬衫', 'Gray Plaid', 1), 3639725187: ('帽子', 'Icy Blue', 0), 3640245267: ('T恤', 'Black', 1), 3645603730: ('衬衫', 'Light Indigo Denim Effect', 1), 3645681823: ('连帽衫', 'Blue Paisley', 1), 3646120771: ('T恤', 'Black', 1), 3646164636: ('上衣', 'Hot Pink', 1), 3651092495: ('衬衫', 'Dark Faded Indigo', 1), 3659742582: ('T恤', 'Black', 1), 3659792171: ('T恤', 'White', 1), 3660286236: ('眼镜', 'Tortoiseshell & Yellow', 0), 3662250175: ('牛仔裤', 'Light Faded Indigo', 2), 3663387314: ('T恤', 'Ocher', 1), 3664363402: ('T恤', 'Stained Pink, Blue & Yellow', 1), 3666950687: ('帽子', 'Dark Blue & Yellow', 0), 3667010754: ('帽子', 'Blue & Red', 0), 3668581546: ('眼镜', 'Tortoiseshell & Brown', 0), 3669106011: ('连帽衫', 'Black', 1), 3669438618: ('衬衫', 'Teal Cow Print', 1), 3670131966: ('长裤', 'Mint', 2), 3670974125: ('短裤', 'Faded Gray Olive Camo', 2), 3671464413: ('T恤', 'Off-White', 1), 3672428560: ('上衣', 'White Heather Melange', 1), 3672518359: ('眼镜', 'Blue', 0), 3672546041: ('短裤', 'Black & Gold', 2), 3673598995: ('短裤', 'Light Faded Indigo', 2), 3683272657: ('眼镜', 'Black & Gray', 0), 3683484424: ('T恤', 'Black', 1), 3687777415: ('T恤', 'Apricot', 1), 3691485481: ('上衣', 'Navy Gothic Script', 1), 3693141152: ('头盔', 'Black', 0), 3694282670: ('T恤', 'Faded Black', 1), 3694843425: ('连帽衫', 'White Heather Melange', 1), 3696676938: ('眼镜', 'Earthy Green & Smoky', 0), 3696886842: ('长裤', 'Black & White', 2), 3697328950: ('连帽衫', 'Light Gray Heather Melange', 1), 3697362859: ('夹克', 'Light Faded Indigo', 1), 3698369009: ('短裤', 'Earthy Green Duck Camo', 2), 3698598505: ('帽子', 'Red & White', 0), 3700781978: ('眼镜', 'Green', 0), 3701536340: ('T恤', 'Black', 1), 3701918214: ('眼镜', 'Black & Blue', 0), 3706813312: ('T恤', 'White', 1), 3708921638: ('眼镜', 'White & Blue', 0), 3714928370: ('上衣', 'Black', 1), 3715082610: ('帽子', 'Blue Animal Print', 0), 3716622207: ('西装外套', 'Taupe', 1), 3725378850: ('连帽衫', 'Black', 1), 3725533855: ('T恤', 'Light Gray Heather Melange', 1), 3730499012: ('T恤', 'Black', 1), 3731310318: ('T恤', 'Burnt Orange', 1), 3732227143: ('帽子', 'Blue-Green Camo', 0), 3740177528: ('短裤', 'Black & White Marbled', 2), 3741317934: ('T恤', 'Stained Ivory', 1), 3743727758: ('夹克', 'Stained Slate Gray', 1), 3745542322: ('上衣', 'White Heather Melange', 1), 3746328947: ('眼镜', 'Red & Black', 0), 3746720166: ('衬衫', 'Black Linen', 1), 3747389683: ('上衣', 'Slate Gray', 1), 3748698786: ('裙子', 'Black Satin', 2), 3750177814: ('短裤', 'Emerald Green', 2), 3750604405: ('牛仔裤', 'Two-Tone Indigo', 2), 3751562620: ('帽子', 'Gray Camo', 0), 3753615987: ('眼镜', 'Clear Brown & Brown', 0), 3753902941: ('T恤', 'Sage Gray', 1), 3754269951: ('衬衫', 'Faded Burgundy & Cream', 1), 3754342047: ('短裤', 'Stained Light Gray', 2), 3757333568: ('夹克', 'Ecru', 1), 3757341700: ('牛仔裤', 'Black Overdye', 2), 3757817031: ('连衣裙', 'Light Blue Lace', 1), 3761133751: ('帽子', 'Faded Black', 0), 3761595418: ('T恤', 'White', 1), 3762581598: ('衬衫', 'Gray & Red Plaid', 1), 3763122689: ('帽子', 'Gray Heather Melange & White', 0), 3764589206: ('短裤', 'Black & White Pinstripe', 2), 3766407435: ('夹克', 'Two-Tone Indigo', 1), 3768925199: ('夹克', 'Medium Bleach Wash', 1), 3769347689: ('眼镜', 'Blue & Black', 0), 3770170266: ('眼镜', 'Clear Blue & Brown', 0), 3770490751: ('短裤', 'Cinnamon Gothic Script', 2), 3773194610: ('T恤', 'Light Gray Heather Melange', 1), 3778613005: ('衬衫', 'Green, Red & Orange Plaid', 1), 3780124143: ('帽子', 'Cherry Red', 0), 3780728477: ('帽子', 'Grass Moss Tiger Camo', 0), 3781318319: ('T恤', 'Faded Black', 1), 3781579094: ('衬衫', 'Scarlet Crochet', 1), 3783794498: ('长裤', 'White Leather', 2), 3788349363: ('帽子', 'Black', 0), 3788670602: ('T恤', 'Navy', 1), 3789907442: ('T恤', 'White & Black', 1), 3790581164: ('T恤', 'White & Red', 1), 3790988832: ('长裤', 'Light Gray Heather Melange', 2), 3796168421: ('上衣', 'Gray Space Dye Melange', 1), 3796734085: ('头盔', 'White & Black', 0), 3797835154: ('长裤', 'White Heather & Black', 2), 3799474842: ('连帽衫', 'Cream', 1), 3803633442: ('眼镜', 'Clear Teal & Blue', 0), 3806616371: ('眼镜', 'Clear Brown & Brown', 0), 3807767176: ('T恤', 'White', 1), 3809937329: ('夹克', 'Black', 1), 3814871296: ('T恤', 'Stained Pale Aqua', 1), 3815658455: ('帽子', 'Gray Moss', 0), 3818716858: ('连衣裙', 'Coral', 1), 3819962831: ('眼镜', 'Black & Red', 0), 3821026882: ('上衣', 'Burgundy Floral', 1), 3823238972: ('衬衫', 'Blue Viscose', 1), 3826739799: ('长裤', 'Black Heather Melange', 2), 3831547869: ('眼镜', 'Black & Blue', 0), 3831619442: ('上衣', 'Coral Sequin', 1), 3832536468: ('衬衫', 'Green, Red & Orange Plaid', 1), 3834097556: ('T恤', 'White Heather Melange', 1), 3835715919: ('西装外套', 'Olive', 1), 3840339007: ('牛仔裤', 'Light Faded Indigo', 2), 3841217281: ('短裤', 'Dark Faded Black', 2), 3841929556: ('眼镜', 'Black & Purple', 0), 3841943565: ('长裤', 'Black', 2), 3843964309: ('帽子', 'White & Navy', 0), 3845064940: ('眼镜', 'Green & Reflective Blue', 0), 3847199724: ('连衣裙', 'Lilac Glitter', 1), 3847656052: ('T恤', 'Powder Blue', 1), 3847664267: ('上衣', 'Cream', 1), 3848360157: ('夹克', 'Navy Zipped', 1), 3850063368: ('T恤', 'Creased Off-White', 1), 3853767604: ('帽子', 'Sand', 0), 3854534043: ('短裤', 'Black & White Logo', 2), 3854583899: ('眼镜', 'Gold & Purple', 0), 3856256956: ('衬衫', 'Icy Blue', 1), 3857444735: ('T恤', 'White', 1), 3857544832: ('面罩', 'Blue & Purple Geometric', 0), 3858606459: ('眼镜', 'Green Flecked & Orange', 0), 3860285513: ('长裤', 'Anthracite Snakeskin', 2), 3861957227: ('连帽衫', 'White & Camo Logo', 1), 3863932793: ('帽子', 'Duck Camo', 0), 3868409983: ('帽子', 'Deep Gray & Black', 0), 3870050660: ('衬衫', 'Jazzy Block Print', 1), 3871015336: ('上衣', 'Ginger', 1), 3873520250: ('连帽衫', 'Black', 1), 3873667560: ('衬衫', 'Ivory', 1), 3874097922: ('T恤', 'Stained Faded Black', 1), 3874652101: ('眼镜', 'Gold & Brown', 0), 3878920599: ('牛仔裤', 'Dark Faded Black', 2), 3880741182: ('帽子', 'Deep Red', 0), 3882293917: ('T恤', 'Ruby Red', 1), 3882437194: ('T恤', 'Black', 1), 3884053760: ('T恤', 'Black', 1), 3884229470: ('上衣', 'Bronze Glitter', 1), 3886263949: ('长裤', 'Olive & White Stripes', 2), 3889370027: ('T恤', 'White', 1), 3889468898: ('T恤', 'Forest Green', 1), 3889748526: ('短裤', 'Khaki & Gray Tiger Camo', 2), 3890632737: ('T恤', 'Light Gray Heather Melange', 1), 3890961244: ('眼镜', 'Bronze & Brown', 0), 3892428518: ('帽子', 'Brown Raffia', 0), 3894232832: ('上衣', 'Purple & White Velvet', 1), 3895557160: ('面罩', 'Gray Heather Melange', 0), 3895632306: ('连衣裙', 'Gold Glitter', 1), 3895692665: ('T恤', 'Forest Green', 1), 3896183183: ('毛衣', 'Dark Blue', 1), 3896243464: ('短裤', 'White & Black', 2), 3896940254: ('夹克', 'Faded Olive', 1), 3901863776: ('上衣', 'Gray Heather Melange', 1), 3907210233: ('帽子', 'Yellow & Pink', 0), 3911819787: ('牛仔裤', 'Black Overdye', 2), 3916555023: ('面罩', 'Purple & Green', 0), 3918544449: ('连衣裙', 'Faded Blue', 1), 3918676487: ('帽子', 'Green, Red & Blue', 0), 3920608143: ('短裤', 'Forest Green', 2), 3921248980: ('眼镜', 'Gold & Yellow', 0), 3921568192: ('帽子', 'Gray Moss', 0), 3924511748: ('帽子', 'Cinnamon', 0), 3925628710: ('连衣裙', 'Burgundy', 1), 3926069432: ('T恤', 'Dark Blue', 1), 3927482670: ('T恤', 'Light Gray Heather Melange', 1), 3932502967: ('短裤', 'Muted Green', 2), 3932989273: ('夹克', 'Black', 1), 3936673958: ('眼镜', 'Pink-Black & Purple', 0), 3936753171: ('裙子', 'Medium Sand Wash', 2), 3939082876: ('T恤', 'Light Yellow', 1), 3943283847: ('短裤', 'Cream Bunny Print', 2), 3944194485: ('长裤', 'Aquamarine & Black', 2), 3945294223: ('上衣', 'Black', 1), 3947519033: ('牛仔裤', 'Medium Faded Indigo', 2), 3949352903: ('T恤', 'Dark Olive', 1), 3951569032: ('夹克', 'Earthy Green', 1), 3951761279: ('T恤', 'Slate Gray', 1), 3952805846: ('T恤', 'Light Pink', 1), 3953122420: ('T恤', 'White', 1), 3953148782: ('夹克', 'Black & White', 1), 3953293365: ('短裤', 'Dusty Blue', 2), 3955450363: ('连帽衫', 'Dark Blue', 1), 3956455381: ('T恤', 'Light Gray Heather Melange', 1), 3959628850: ('牛仔裤', 'Cream', 2), 3961929701: ('T恤', 'Light Yellow', 1), 3964441216: ('裙子', 'Mint', 2), 3964478599: ('T恤', 'Black', 1), 3967188746: ('长裤', 'Navy, Red & White Stripe', 2), 3970139480: ('衬衫', 'Faded Black & Gray', 1), 3970669393: ('眼镜', 'Black Geometric & Blue', 0), 3970829489: ('长裤', 'Light Gray Heather Melange', 2), 3971009433: ('上衣', 'White', 1), 3971362823: ('短裤', 'Red Floral Line', 2), 3973878323: ('长裤', 'Ivory', 2), 3975489071: ('眼镜', 'Brown & Amber', 0), 3977702370: ('眼镜', 'Clear Red & Blue', 0), 3980757738: ('长裤', 'White Heather Melange', 2), 3982036632: ('长裤', 'Rich Olive', 2), 3983233512: ('短裤', 'Stained Blue', 2), 3984597141: ('夹克', 'Dark Sand Wash', 1), 3984864549: ('帽子', 'Vibrant Magenta', 0), 3987098814: ('短裤', 'Black Cotton Pinstripe', 2), 3988475116: ('短裤', 'Cream & Brown Pinstripe', 2), 3989176132: ('短裤', 'Coral Nautical', 2), 3990427894: ('短裤', 'Black', 2), 3992234805: ('牛仔裤', 'Light Faded Indigo', 2), 3992861040: ('衬衫', 'Black', 1), 3993070315: ('夹克', 'Sand Wash & Gold Embroidered', 1), 3996271988: ('短裤', 'Beige Duck Camo', 2), 3996315930: ('衬衫', 'Dark Green & Orange Plaid', 1), 4002409865: ('T恤', 'White, Warning! Big Booty', 1), 4003456623: ('T恤', 'Black', 1), 4004716291: ('T恤', 'White Heather Melange', 1), 4006579095: ('短裤', 'Dark Faded Indigo', 2), 4007599846: ('夹克', 'Black Zipped', 1), 4009324203: ('眼镜', 'Black', 0), 4012621803: ('头盔', 'White & Red', 0), 4013508671: ('T恤', 'Navy', 1), 4015153012: ('牛仔裤', 'Medium Faded Indigo', 2), 4016229496: ('帽子', 'Brown Plaid', 0), 4020472304: ('面罩', 'Black & Lime', 0), 4026831387: ('眼镜', 'Red & Black', 0), 4028420095: ('衬衫', 'Purple & Orange Camo', 1), 4029413677: ('长裤', 'Forest Green & Taupe', 2), 4029683970: ('眼镜', 'Green Tiger & Blue', 0), 4032732807: ('眼镜', 'Neon Camo', 0), 4033725887: ('短裤', 'Deep Olive Camo', 2), 4045167976: ('衬衫', 'Blue & White Stripes', 1), 4045452335: ('帽子', 'White, Cyan & Orange', 0), 4050085139: ('夹克', 'Stained Light Tan', 1), 4050240025: ('长裤', 'Lime Green & Black Stripes', 2), 4051947455: ('连帽衫', 'Cornflower Blue', 1), 4053562182: ('夹克', 'Dark Faded Black', 1), 4055085523: ('牛仔裤', 'White', 2), 4056438461: ('长裤', 'Light Gray Heather Melange', 2), 4059342790: ('T恤', 'Ivory', 1), 4060317748: ('长裤', 'Navy', 2), 4060588640: ('夹克', 'Worn Beige', 1), 4061881170: ('眼镜', 'Magenta & Orange', 0), 4066386959: ('T恤', 'Black', 1), 4071218197: ('上衣', 'Black & White Velvet', 1), 4071989595: ('帽子', 'Black', 0), 4072300130: ('长裤', 'Gray Digital Camo', 2), 4077789240: ('短裤', 'Black & Red Logo', 2), 4078926359: ('T恤', 'Faded Raspberry', 1), 4079480664: ('连帽衫', 'Off-White', 1), 4079820713: ('衬衫', 'Black Checkered Satin', 1), 4086441064: ('短裤', 'Black & Gold Tiger Print', 2), 4086648239: ('T恤', 'Light Yellow', 1), 4089150305: ('T恤', 'Dusty Blue', 1), 4089658097: ('长裤', 'Gray Heather Melange', 2), 4092683024: ('裙子', 'Navy', 2), 4093645395: ('上衣', 'Dark Red', 1), 4093843419: ('衬衫', 'Classic Blue', 1), 4094530453: ('短裤', 'Sun Bleached Navy', 2), 4094667524: ('T恤', 'Black', 1), 4095541206: ('眼镜', 'Tortoiseshell & Purple', 0), 4099479184: ('上衣', 'Black', 1), 4099858441: ('上衣', 'Black', 1), 4100885661: ('短裤', 'Coral-Light Blue Ombré', 2), 4101742849: ('牛仔裤', 'Medium Faded Indigo', 2), 4103276483: ('T恤', 'Faded Dark Blue', 1), 4105171972: ('衬衫', 'White', 1), 4112719472: ('长裤', 'Gray & White Striped', 2), 4119714197: ('衬衫', 'Navy, Blue & Red', 1), 4120551564: ('上衣', 'Aquamarine', 1), 4122148020: ('T恤', 'Faded Tangerine', 1), 4123661507: ('T恤', 'White', 1), 4125208214: ('夹克', 'Muted Brown Leather', 1), 4125950500: ('衬衫', 'Dark Blue', 1), 4126370288: ('连帽衫', 'Black & White Text', 1), 4126692061: ('短裤', 'Gray & White Stitching', 2), 4128442573: ('夹克', 'Medium Faded Indigo', 1), 4129466324: ('衬衫', 'Olive', 1), 4131490856: ('T恤', 'Apricot', 1), 4132808495: ('上衣', 'Black & White Striped', 1), 4133594930: ('眼镜', 'Gray & Blue', 0), 4135106362: ('T恤', 'Black Diamanté', 1), 4136477855: ('连衣裙', 'Cream', 1), 4136661828: ('连衣裙', 'Chartreuse Rhinestone Lace', 1), 4136972816: ('夹克', 'Light Pink', 1), 4144066082: ('面罩', 'Yellow & Blue', 0), 4145501708: ('上衣', 'Classic Blue', 1), 4146869791: ('T恤', 'Black', 1), 4147674362: ('衬衫', 'Ivory Crochet', 1), 4149808272: ('上衣', 'Grape', 1), 4150675082: ('上衣', 'Midnight Blue', 1), 4150769725: ('衬衫', 'Black, White & Gold', 1), 4153482440: ('上衣', 'Sky Blue', 1), 4157835025: ('衬衫', 'Black', 1), 4162647822: ('T恤', 'Black & Gold', 1), 4162877195: ('T恤', 'White', 1), 4165590697: ('T恤', 'Warm Taupe', 1), 4166300883: ('眼镜', 'Black & Green', 0), 4168692367: ('T恤', 'Black', 1), 4171623253: ('连衣裙', 'Midnight Blue Pinstripe', 1), 4175789127: ('短裤', 'Faded Black Rhinestone', 2), 4178798828: ('上衣', 'White & Black Velvet', 1), 4179607054: ('T恤', 'Black', 1), 4180144970: ('T恤', 'Almond', 1), 4182290367: ('T恤', 'Stained Gray Moss', 1), 4182883792: ('长裤', 'Navy, Red & Yellow', 2), 4183280479: ('帽子', 'Indigo & Red', 0), 4184192855: ('帽子', 'White & Cyan', 0), 4184978653: ('眼镜', 'Gray Geometric & Blue', 0), 4188532423: ('T恤', 'Moss Green', 1), 4190443042: ('帽子', 'Black & Pink', 0), 4190758636: ('帽子', 'Black & Reflective Logo', 0), 4191955918: ('牛仔裤', 'Medium Faded Indigo', 2), 4192656230: ('T恤', 'Apricot', 1), 4193613245: ('眼镜', 'Silver & Mirrored', 0), 4202125323: ('上衣', 'Olive Rhinestone', 1), 4202141159: ('短裤', 'Yellow', 2), 4202772743: ('T恤', 'Red', 1), 4203610640: ('衬衫', 'Dark Faded Black', 1), 4205804129: ('帽子', 'Red & White', 0), 4209705104: ('T恤', 'Stained Strawberry', 1), 4213007768: ('牛仔裤', 'Muted Green', 2), 4213564163: ('连帽衫', 'Midnight Blue', 1), 4214633307: ('衬衫', 'White', 1), 4216055162: ('帽子', 'Beige', 0), 4216202577: ('衬衫', 'Peach & Cream Plaid', 1), 4217334006: ('上衣', 'Taupe', 1), 4222884631: ('T恤', 'Black', 1), 4223109018: ('面罩', 'Paisley Pattern', 0), 4223672958: ('短裤', 'Faded Black', 2), 4223749230: ('上衣', 'Dark Faded Indigo', 1), 4224079104: ('衬衫', 'Faded Navy & Gray', 1), 4225130460: ('短裤', 'Gray Camo', 2), 4227390794: ('T恤', 'Black', 1), 4229191076: ('衬衫', 'Dark Teal', 1), 4231330105: ('牛仔裤', 'White', 2), 4233563284: ('帽子', 'Deep Olive', 0), 4233630719: ('夹克', 'Light Gray Wash', 1), 4234149476: ('牛仔裤', 'Medium Sand Wash', 2), 4237542037: ('衬衫', 'Ivory Multi Swirl', 1), 4237834900: ('帽子', 'Dusty Blue', 0), 4238452776: ('帽子', 'Faded Gray', 0), 4242455352: ('眼镜', 'Black & Blue', 0), 4244909286: ('眼镜', 'White & Pink', 0), 4247123216: ('夹克', 'Dark Faded Black', 1), 4251939052: ('T恤', 'Cornflower Blue', 1), 4253951882: ('短裤', 'Charcoal', 2), 4258981859: ('夹克', 'Black', 1), 4262298583: ('T恤', 'Black', 1), 4267500719: ('上衣', 'Light Gray Heather Melange', 1), 4269639749: ('短裤', 'Light Gray Melange & White', 2), 4271237316: ('长裤', 'Black & White Stripe', 2), 4274087843: ('西装外套', 'Black Satin', 1), 4276267478: ('衬衫', 'Bleached Slate Blue & Red', 1), 4276338860: ('T恤', 'Black', 1), 4279440695: ('短裤', 'Dark Teal & Palm Stripe', 2), 4280696501: ('T恤', 'Dark Teal', 1), 4281338352: ('衬衫', 'Black & Brown Striped', 1), 4283877776: ('T恤', 'Muted Brown', 1), 4284371114: ('帽子', 'Black & Pink', 0), 4286257084: ('眼镜', 'Gold & Clear', 0), 4287689573: ('T恤', 'Black', 1), 4290702995: ('衬衫', 'Midnight Blue', 1), 4291432064: ('夹克', 'Faded Indigo Contrast Collar', 1), 4292296978: ('帽子', 'Tan Camo, Blue & White', 0)}
MODELS15={18171275583340276: [['水上出租', '航尔'], ['海上計程車', '赫爾斯']], 31446519451389102: [["'19猛牛", '冒险家'], ["'19 猛牛", '冒險家']], 103717521308713796: [['300-H', '麦鸡'], ['鴴翼 300-H', '']], 117567044726558584: [['公路霸者', '威皮'], ['公路霸者', '威皮']], 247670479001311648: [['脉动摩托', ''], ['脈動機車', '']], 324116788482700613: [['不法之徒', '莫坎'], ['亡命之徒', '默肯']], 460743668662276802: [["'72高潮", '西部'], ["'72 高潮", '西部']], 513156435408856268: [["'83慕彻", '威拉德'], ["'83 遊蕩者", '威勒']], 525868502307113925: [['SFB 1000', '长崎'], ['長崎 SFB 1000', '']], 627455461858053932: [['查沃斯XS', '丁卡'], ['凱渥 XS', '丁卡']], 648574286419326718: [['野牛1800', '冒险家'], ['野牛 1800', '冒險家']], 676686451839025291: [["'98超速", '卡林'], ["'98 費洛奇", '卡林']], 678329915459167755: [['追捕者XL', '敦追里'], ['追捕者 XL', '敦追里']], 789611029620556702: [['500', '刀锋'], ['刀片 500', '']], 844985611348468699: [['警用防暴车', '威霸'], ['警用鎮暴者', '威霸']], 847544086752653647: [['大脚霸王XT', '威皮'], ['大腳霸王 XT', '威皮']], 861892048678310215: [["'72斗牛士", '绝致'], ["'72 鬥牛士", '絕緻']], 1181326864803166324: [['冒险家泽地爆冲', ''], ['冒險家沼澤爆破者', '']], 1191219609255304245: [['风鳄', '风鳄'], ['風鱷', '風鱷']], 1196874572197251855: [['剑鱼', '冒险家'], ['朵拉多', '冒險家']], 1203977184266500266: [["'67公路霸者巴吉版", ''], ["'67公路霸者巴吉版", '']], 1212352123865167067: [['桑切斯', '麦霸子'], ['桑切斯', '麥霸子']], 1307996280692985472: [['农夫', '绝致'], ['屌王', '絕緻']], 1345744975305762940: [['海卫', '丁格思'], ['巡衛', '汀格斯']], 1381096945972477659: [['托兰', '惊涛'], ['托藍', '柯爾達']], 1422666685261715039: [['水中灵', '惊涛'], ['雅庫魯娜', '柯爾達']], 1487600415379570817: [['矿石搬运车', ''], ['礦石搬運車', '']], 1493058536697965462: [['好运', '拉格尔'], ['幸運號', '拉格爾']], 1700309572028843478: [['利雅塔', '威皮'], ['力雅塔', '威皮']], 1714695428925531216: [['玉米饼餐车', '威霸'], ['塔可餐車', '威霸']], 1721641515765811298: [['王者', '皇霸天'], ['王者', '皇霸天']], 1771234920126472728: [['思快乐快艇', '诗津'], ['思快樂', '詩津']], 1898227400649437330: [['格蕾塔', '毕福'], ['格蕾塔', '畢福']], 1977593227578567511: [['超级沃利托', ''], ['超級伏里托', '']], 2116826416342310429: [['海上魔女', ''], ['海洋女巫', '']], 2172108360521810234: [['叉它', ''], ['堆高機', '']], 2183220196488430103: [['铁腕地狱火', '冒险家'], ['鐵腕地獄之火', '冒險家']], 2418105729529590281: [['马绍尔', '威皮'], ["'72 馬紹爾", '威皮']], 2437861452093230812: [["'78安旅者", '鱼鹰'], ["'78 安旅者", '奧斯普瑞']], 2515733443155615487: [['小海鲨', ''], ['小海鯊', '']], 2535853890323123407: [['宇航', '菲斯特'], ['艾斯創', '菲斯特']], 2536843001671917556: [['速神', '贝飞特'], ['神射手', '貝飛特']], 2576480000709855562: [['8F尾随者', '奥北'], ['8F 尾流王者', '奧北']], 2683940402325085273: [['狄普娜', '惊涛'], ['迪卜納', '柯爾達']], 2691387440336582801: [["'95迅走", '威拉德'], ["'95 疾步", '威勒']], 2755056343425108730: [["'80刺刑官", '绝致'], ["'80 穿刺者", '絕緻']], 2816609221309675073: [['运兵直升机', '豪纳斯'], ['運輸鮑伯', '豪納斯']], 2822911041220643366: [["'70追索者", '威皮'], ["'70 回收者", '威皮']], 3182617275935001639: [["'85旅行家", '丁卡'], ["'85 旅行家", '丁卡']], 3194065118074548339: [['追索者', '威皮'], ['回收者', '威皮']], 3259147489888684992: [['巡游', ''], ['遠行者', '']], 3317870305624951388: [['迪布达', '贝飞特'], ['迪布達', '貝飛特']], 3341450988756031823: [['猛骡', '麦霸子'], ['猛騾', '麥霸子']], 3423228765099394736: [["'32赫斯勒", '威皮'], ["'32 赫士勒", '威皮']], 3459683796912841697: [['活力够ZX敞篷版', '绝致'], ['活力夠 ZX 敞篷版', '絕緻']], 3476724025860191761: [['阿尔维诺V1', '普林西比'], ['艾維諾 V1', '準則']], 3610609530725362605: [['塞弗', '绝品'], ['密語', '絕品']], 3657658856488226682: [['内帕', '丁格思'], ['尼帕', '汀格斯']], 3695891534075585182: [['初代', '亚班尼'], ['初代', '亞班尼']], 3951261469457571535: [['飞骡', ''], ['快捷天騾', '']], 3966511828303576789: [['斯国一', '丁卡'], ['斯國一', '丁卡']], 4016019437589562473: [['拓荒者', 'HVY'], ['開荒者', 'HVY']], 4055903657333338437: [["'99农耕机", '杰克西皮'], ["'99 農耕者", '傑克謝普']], 4109455498730278833: [['PMP 700', '赛乐斯特'], ['賽樂斯特 PMP 700', '']], 4196071433260949225: [["'67约塞米蒂", '绝致'], ["'67 優勝美地", '絕緻']], 4253210862246962547: [['救护车', '绝致'], ['救護車', '絕緻']], 4263521707752002673: [['充气火烈鸟', ''], ['充氣紅鶴', '']], 4376727827002977812: [['宝玛速', ''], ['步輪速', '']], 4415183390328787506: [["'72郁金", '绝致'], ["'72 鬱金香", '絕緻']], 4469476799515847890: [['爱硕普GZ', '卡林'], ['愛碩普 GZ', '卡林']], 4486922621981748157: [['装甲运兵车', '豪纳斯'], ['豪納斯 APC', '']], 4498072333003939997: [['雷克卓', '普林西比'], ['雷克托', '準則']], 4543447075937695484: [["'80洋基", '州际'], ["'80 拖北者", '州際']], 4609827262511533262: [["'77明日之星", '亚班尼'], ["'77 明日之星", '亞班尼']], 4654803250522366013: [['行者ST-D', ''], ['行者 ST-D', '悠遊']], 4817867807700235793: [['卡马乔', '卡尼斯'], ['卡馬喬', '卡尼斯']], 4940973311321385097: [["'61噬日", '天狼星'], ["'61 掠日", '天狼星']], 4943414464698026790: [['MB2-10', '乔氏'], ['喬氏 MB2-10', '']], 5040672749985713378: [['嚎叫者', '菲斯特'], ['怒吼者', '菲斯特']], 5047103501045961425: [['APOC', '绝品'], ['天啟', '絕品']], 5138613748331269694: [['破路', '沃尔特'], ['克魯士', '華特']], 5154447208321042700: [['L35P', ''], ['L35P', '']], 5229451160342421047: [['女妖', '冒险家'], ['女妖', '冒險家']], 5237276501438428472: [["'68种马", '卡拉斯科'], ["'68 公馬", '克萊斯科']], 5284663254257950874: [["'85卫士", '绝品'], ["'85 衛士", '絕品']], 5298417320094604909: [['救护车', '州际'], ['救護車', '州際']], 5313316055666191939: [['白狗巴士', '威夫勒'], ['白狗巴士', '威弗勒']], 5336896885622035770: [["'07猛牛", '冒险家'], ["'07 猛牛", '冒險家']], 5440966330245787971: [['维鲁斯', '丁卡'], ['維勒斯', '丁卡']], 5452187213200274093: [['XLS', '贝飞特'], ['貝飛特 XLS', '']], 5494415729063669548: [["'85福多", '卡林'], ["'85 福多", '卡林']], 5560343913901125796: [["'74瓦魔狮", '绝致'], ["'74 巴默思", '絕緻']], 5583647202397930285: [['组装车', '雷诺兹'], ['組裝車', '雷諾茲']], 5695526504060554867: [['里奇威', '豪纳斯'], ['里奇威', '豪納斯']], 5735121224516771507: [["'92爱国者", '巨象'], ["'92 愛國者", '巨象']], 5765452340371137556: [["'84山猫XL", '绝致'], ["'84 絕緻雄貓 XL", '']], 5774042281160862791: [['曼切兹', '麦霸子'], ['曼切茲', '麥霸子']], 5781860378626315263: [['莎夫特V12', '贝飞特'], ['莎夫特 V12', '貝飛特']], 5908196223460869987: [['隆班单车', '沃尔特'], ['羅姆單車', '華特']], 6026929755746339899: [['狂热', '匹西亚'], ['狂怒者', '皮契亞']], 6058663190313433033: [['大脚霸王XL', '威皮'], ['大腳霸王 XL', '威皮']], 6059052309940044474: [["'96炼狱魔", '佩嘉西'], ["'96 經典煉獄魔", '佩嘉西']], 6242327298053030229: [['湛蓝', '小海鲨'], ['蔚藍駛徒', '小海鯊']], 6367401822920825012: [['毫厘', '麦霸子'], ['約塔', '麥霸子']], 6412123638650309306: [['警用小蛮牛', '白金汉'], ['警用小蠻牛', '白金漢']], 6414277827036200048: [['皮划艇', '浪尖'], ['獨木舟', '克瑞斯特']], 6431860948985672934: [['珍水', '惊涛'], ['莎莎號', '柯爾達']], 6634267207424910436: [['赛德娜', '小海鲨'], ['賽德娜', '小海鯊']], 6649301265952672549: [["'65公路霸者", '威皮'], ["'65 公路霸者", '威皮']], 6685067062190755394: [['小蜘蛛', '塔西'], ['拉格諾', '塔錫']], 6818021434759871002: [["'65风流海盗", '亚班尼'], ["'65 風流海盜", '亞班尼']], 6932418089050504450: [["'95野牛", '冒险家'], ["'95 野牛", '冒險家']], 6947702328788394553: [["'78郁金M-100", '绝致'], ["'78 絕緻鬱金香 M-100", '']], 7054783974246940508: [['机场牵引车', '威霸'], ['牽引者', '威霸']], 7259815346194239890: [['蚜虫', '冒险家'], ['蚜蟲', '冒險家']], 7324098971510099885: [["'70劲牛", '威皮'], ["'70 鋼納多", '威皮']], 7467473949121445204: [['天行巨兽', '麦鸡'], ['天行巨獸', '鴴翼']], 7514937227570359335: [['巴士', '威夫勒'], ['巴士', '威弗勒']], 7733206021898863730: [["'65奇诺", '敦追里'], ["'65 奇諾", '敦追里']], 7782370505907257505: [['P-996天煞', '豪纳斯'], ['P-996 天煞', '豪納斯']], 7829905029030591017: [["'93大角星", '敦追里'], ["'93 星熊", '敦追里']], 7867317673506798561: [["'98小驴", '绝致'], ["'98 屌客", '絕緻']], 8130490796037204939: [['BMX', '坚石'], ['BMX', '坚石']], 8187079423582684709: [['020', '博彻'], ['博徹 020', '']], 8230100070932961694: [["'98史塔尼亚", '威皮'], ["'98 史塔尼亞", '威皮']], 8233599377824455363: [["'67不羁", ''], ["'67不羁", '']], 8242143579227255310: [['小蛮牛', '白金汉'], ['小蠻牛', '白金漢']], 8265532637466835334: [['速达', '威皮'], ['夕浮', '威皮']], 8275293391751858700: [['公路霸者GT', '威皮'], ['公路霸者 GT', '威皮']], 8286398787812569035: [['卡拉卡拉四驱车', '威皮'], ['卡拉卡拉四驅車', '威皮']], 8317311336904344083: [['碳纤RS', '长崎'], ['碳纖 RS', '長崎']], 8375959711048521063: [['赫名', '拉格尔'], ['海明號', '拉格爾']], 8672188792350232109: [['高尔夫球车', '麦霸子'], ['高爾夫球車', '麥霸子']], 8673100482838768571: [['苦恶鸟', '戴克'], ['克雷克', '德卡']], 8675225635524739576: [['浮桥船', '航尔'], ['浮筒船', '赫爾斯']], 8700356368579077598: [["'85林地", '赛乐斯特'], ["'85 茂林", '賽樂斯特']], 8730718781868672105: [['惊涛', '惊涛'], ['柯爾達', '柯爾達']], 8918413867786842448: [["'64曼巴GT", '绝致'], ["'64 絕緻曼巴 GT", '']], 9025383209345840219: [["'77不死鸟", '英庞提'], ["'77 不死鳥", '英奔堤']], 9179884299607972142: [['轮椅', ''], ['輪椅', '']], 9287514383607640020: [['易骑得', '佩罗'], ['埃羅德', '佩羅']], 9312119474612484233: [['劲旅', '豪纳斯'], ['旅團', '豪納斯']], 9323600448142163316: [['D7700', '绝致'], ['絕緻 D7700', '']], 9348849574835162371: [['野牛', '冒险家'], ['野牛', '冒險家']], 9349894838657295860: [['阿卡尼', '绝致'], ['茜影', '絕緻']], 9395192468004186519: [['DZY 80', ''], ['DZY 80', '']], 9429177988427130778: [['斯威夫特', '白金汉'], ['斯威夫特', '白金漢']], 9457411032192820451: [['犀牛坦克', '豪纳斯'], ['犀式坦克', '豪納斯']], 9772255855295949282: [['情欲猎手XT', '冒险家'], ['情慾獵手 XT', '冒險家']], 9778659340651013038: [['喷洒机', ''], ['噴灑機', '']], 9779225428863290159: [['爱时吉', '普林西比'], ['愛時吉', '準則']], 9902457811027149547: [['约塞米蒂1500', '绝致'], ['優勝美地 1500', '絕緻']], 9917202822979879694: [["'69铁腕改装版", '冒险家'], ["'69 鐵腕改裝款", '冒險家']], 10081073782777390670: [['女武神', '白金汉'], ['女武神', '白金漢']], 10210704762562333287: [["'85皇霸天", '亚班尼'], ["'85 皇霸天", '亞班尼']], 10279743296134791066: [['E帆', 'E驰'], ['翩-E', '旭浮-E']], 10320830493465602789: [['野牛3800', '冒险家'], ['野牛 3800', '冒險家']], 10366427337349430432: [['威霸租赁巴士', ''], ['威霸租賃巴士', '']], 10451482001598889476: [['扼喉', '欧斯洛'], ['咽喉', '歐斯洛']], 10462620573431590012: [['艾梅鲁斯', '培罗'], ['艾默瑞思', '培羅']], 10594749481787285056: [['撒播机', ''], ['撒布機', '']], 10709750168796204189: [['阿瓦鲁斯', 'LCC'], ['阿瓦勒斯', 'LCC']], 10830653490946010999: [['秃鹰直升机', '博彻'], ['兀鷹', '博徹']], 10850578793302824192: [["'74游侠", '冒险家'], ["'74 遊俠", '冒險家']], 10866858710791361773: [['阿留申', '威皮'], ['阿留申', '威皮']], 10872112794583850865: [["'79游侠XL", '冒险家'], ["'79 冒險家遊俠 XL", '']], 10878337552373626857: [['艳妇D10', '非凡'], ['風情 D10', '非凡']], 10898255359002573277: [['密探S', '奥北'], ['密探 S', '奧北']], 10980171873391739514: [['特拉克斯', '特卢菲'], ['瑟雷斯', '特盧菲']], 11015672712641680957: [['瑞巴GTS', '绝品'], ['瑞巴拉 GTS', '絕品']], 11195942752798831319: [['罗德', '拉格尔'], ['羅德', '拉格爾']], 11417308950690934252: [['君主107', '西部'], ['君主 107', '西部']], 11463707474464827995: [['泵浦消防车', 'MTL'], ['磅浦者', 'MTL']], 11468943331842099599: [["'95野牛900", '冒险家'], ["'95 冒險家野牛 900", '']], 11536137188153985130: [['奔牛', '佩嘉西'], ['奔牛', '佩嘉西']], 11604564543252453441: [['流光216-C', ''], ['閃流 216-C', '']], 11613950969998347201: [['夏玛尔', '白金汉'], ['夏瑪爾', '白金漢']], 11734565386760600251: [['搬运者', '卡莱特'], ['搬運者', '卡特萊特']], 11754113432884291404: [['夜刃', '西部'], ['暗夜之刃', '西部']], 11797874807166940977: [['守护者TX2', '威皮'], ['守護者 TX2', '威皮']], 11837036117309867246: [['洒药机', '博彻'], ['噴灑者', '博徹']], 11882793486588112711: [['光耀', '长崎'], ['寧比', '長崎']], 11893758131489834271: [['岚山XL', '威皮'], ['峻嶺 XL', '威皮']], 11978355161082608895: [['DZY 200', ''], ['DZY 200', '']], 11981662386627522969: [["'72异类", '赛乐斯特'], ["'72 異變", '賽樂斯特']], 12040959499099161976: [['海雀', '长崎'], ['海雀', '長崎']], 12103054146143717244: [["'95猎豹", '古罗帝'], ["'95 獵豹", '古羅帝']], 12170331168034912341: [['砂通天', '乔氏'], ['砂通天', '喬氏']], 12175073570240466307: [["'95刺刑官SZ", '绝致'], ["'95 絕緻穿刺者 SZ", '']], 12344635415458762368: [['汗血宝马', '古罗帝'], ['汗血寶馬', '古羅帝']], 12358642506230015886: [["'97半影使者FF", '麦霸子'], ["'97 麥霸子半影使者 FF", '']], 12360855017538302404: [['岚山', '威皮'], ['峻嶺', '威皮']], 12377757300431879028: [['鞭尸者', '西部'], ['搥屍者', '西部']], 12422856683956595551: [['行者', ''], ['行者', '悠遊']], 12559534080730510078: [["'77匪徒", '毕福'], ["'77 亡徒", '畢福']], 12590912742375795816: [["'82攀登者", '卡尼斯'], ["'82 爬行者", '卡尼斯']], 12648349130195078460: [['L20S', '猎饵追猎者'], ['L20S', '誘惑掠奪者']], 12662310625221241446: [['旅居', '冒险家'], ['過境者', '冒險家']], 12663599979183141709: [['嘟嘟鸟', '巨象'], ['嘟嘟鳥', '巨象']], 12735738313113140322: [["'71乐园", '绝致'], ["'71 綠野", '絕緻']], 12802251476431192171: [["'97班森", '州际'], ["'97 班森", '州際']], 12902680983249771200: [['威拉德', ''], ['威勒', '']], 13087457906147679258: [["'32高小夫", '威皮'], ["'32 高球車", '威皮']], 13139836601949135753: [['Inflatable Towring', ''], ['Inflatable Towring', '']], 13174397604025125856: [['小牛', '佩嘉西'], ['維塔羅', '佩嘉西']], 13207718269705341214: [["'81瓦尔顿", '绝致'], ["'81 瓦爾頓", '絕緻']], 13306237612107520108: [['先驱者', '佩罗'], ['先驅者', '佩羅']], 13358202554212605815: [["'82高尔夫球车", '麦霸子'], ["'82 高爾夫球車", '麥霸子']], 13382801838528736485: [["'55山猫500", '绝致'], ["'55 絕緻雄貓 500", '']], 13460974811165906995: [['水上侯爵', '惊涛'], ['水上侯爵', '柯爾達']], 13539355332473145768: [['双T', '丁卡'], ['雙\xa0T', '丁卡']], 13596109749957655517: [['维瓦尼特', '卡林'], ['維瓦尼特', '卡林']], 13646225374272724420: [["'99拦截者", '州际'], ["'99 攔截者", '州際']], 13765939203014248847: [['史塔尼亚G2', '威皮'], ['史塔尼亞 G2', '威皮']], 13813022533371114794: [['炎魔', '卡尼斯'], ['岩魔', '卡尼斯']], 14089232877870024219: [['驳乐', '威皮'], ['接駁者', '威皮']], 14175420024346661376: [['015A', '博彻'], ['博徹 015A', '']], 14199882067040755861: [["'56大满贯皮卡", '威皮'], ["'56 斯拉姆萬", '威皮']], 14248635180597722223: [['平板船', '航尔'], ['平板船', '赫爾斯']], 14256067436064921054: [['B3000挖掘机', ''], ['B3000 挖土機', '']], 14258373433626042666: [['风暴', '佩嘉西'], ['泰皮斯達', '佩嘉西']], 14283308060061903316: [["'72恩斗罗", '丁卡'], ["'72 恩迪羅", '丁卡']], 14305799222273434799: [['气动自行车', '极限耐力'], ['空力車', '鞍督力']], 14408781906382004980: [['FCR\xa01000', '绝品'], ['絕品 FCR 1000', '']], 14423985872178812834: [['潜浪', '潜浪'], ['澎波拉', '澎波拉']], 14486770658509380223: [['巡航者', '沃尔特'], ['巡航者', '華特']], 14533552463774807379: [['公路霸者ASP', '威皮'], ['公路霸者 ASP', '威皮']], 14559430414183005226: [['小艇', '丁格思'], ['科莫', '汀格斯']], 14615919889085552136: [['韦柯特', '皇霸天'], ['威特', '皇霸天']], 14901893074708208958: [['史普兹', '贝飞特'], ['斯布里茨', '貝飛特']], 15077074669085109813: [["'88陆上彗星", '菲斯特'], ["'88 陸上彗星", '菲斯特']], 15085659874731235005: [["'50赫耳墨斯", '亚班尼'], ["'50 荷米斯", '亞班尼']], 15108582726376995943: [['弗拉图斯', '白金汉'], ['沃拉圖斯', '白金漢']], 15249642354556650851: [["'90挽歌", '爱尼仕'], ["'90 輓歌", '愛尼仕']], 15500042610815837740: [["'64艳妇", '非凡'], ["'64 風情", '非凡']], 15613278184560443971: [['FR36', '深水'], ['深水 FR36', '']], 15660669527664153714: [["'20刺刑官", '绝致'], ["'20 穿刺者", '絕緻']], 15671598896031516285: [['帕拉贡', '阿斯科'], ['帕拉岡', '阿斯柯特']], 15688549750770326888: [["'92松鸡", '威拉德'], ["'92 古洛斯", '威勒']], 15699463240223059152: [['车辆运送车', 'MTL'], ['運派可', 'MTL']], 15733590172874573585: [['安尼姆斯', '奥北'], ['艾尼牧斯', '奧北']], 15799641123252345310: [['推土车', 'HVY'], ['推土車', 'HVY']], 15992150623448149906: [['倾卸车', '卡莱特'], ['傾卸比福', '卡特萊特']], 16045333113900419884: [['争夺者', '卡林'], ['爭奪者', '卡林']], 16135746445252052170: [['吉伯力', '白金汉'], ['皇禧', '白金漢']], 16177792327322121989: [['灵气', '麦鸡'], ['尼姆巴思', '鴴翼']], 16206002601420149795: [["'59虚华", '亚班尼'], ["'59 德凡尼帝", '亞班尼']], 16217118632961914489: [['骑兵XL', '亚班尼'], ['騎兵 XL', '亞班尼']], 16236743776736710314: [["'73沙丘征服者", ''], ["'73 沙丘征服者", '']], 16346764879588007681: [['佐路索', '格兰馥玛'], ['佐盧索', '戈弗瑪']], 16372257498914570219: [['TH42伸缩臂叉车', ''], ['TH42 伸縮臂叉裝機', '']], 16383898164365532223: [['温莎敞篷版', '白金汉'], ['溫德莎開篷版', '白金漢']], 16392241218105371120: [['霓虹', '菲斯特'], ['霓虹', '菲斯特']], 16533660091937802625: [["'55史塔尼亚", '威皮'], ["'55 史塔尼亞", '威皮']], 16631832698283991084: [["'84叛逆男女", '卡林'], ["'84 叛逆男女", '卡林']], 16657837110202420246: [['矮牛', '威皮'], ['低調強者', '威皮']], 16773216968621021634: [['号角', '号角'], ['澄澈號', '']], 16908268295378605781: [['农夫3600LX', '绝致'], ['屌王 3600LX', '絕緻']], 16910772455510270589: [['艳妇', '非凡'], ['風情', '非凡']], 16970195210769138784: [['白垩', '拉格尔'], ['白堊號', '拉格爾']], 17004483885797343714: [["'90套索", '威拉德'], ["'90 拉索", '威勒']], 17202315358341490688: [['机场巴士', '威夫勒'], ['機場巴士', '威弗勒']], 17210828000596128025: [['700\xa0GT', '飙速'], ['700\xa0GT', '飙速']], 17224494249454778793: [['犁沟TC 2350', ''], ['犁溝號 TC 2350', '']], 17267201329986978199: [["'81魅影改装版", '乔氏'], ["'81 魅影改裝款", '喬氏']], 17275214902795363685: [['厢村', '威霸'], ['廂村', '威霸']], 17321337392738566642: [['陆上彗星S2', '菲斯特'], ['陸上彗星 S2', '菲斯特']], 17435684866212487305: [['澜波', '威皮'], ['瀾波', '威皮']], 17443122091554957372: [['雷电', '旋风'], ['雷電', '旋風']], 17443378196988078071: [['半影使者', '麦霸子'], ['半影使者', '麥霸子']], 17486952563902792840: [['莽汉', '冒险家'], ['莽夫', '冒險家']], 17530313347578875759: [['施肥人', ''], ['堆肥者', '']], 17711772885466529744: [['行李拖车', 'HVY'], ['行李拖車', 'HVY']], 17771880456885891124: [['致远', '卡林'], ['奧蘭德', '卡林']], 17810948827044002747: [['街头烈焰', '长崎'], ['街頭烈焰', '長崎']], 17895539926965321927: [['入侵者', '卡林'], ['入侵者', '卡林']], 17902474056484796725: [['岚山皮卡', '威皮'], ['峻嶺貨卡', '威皮']], 17955892162465520622: [['CR5013', 'MTL'], ['MTL CR5013', '']], 17998107108246367213: [['野鸭', '麦鸡'], ['綠頭鴨', '鴴翼']], 18050021943888381916: [['小淘', '长崎'], ['道之舟', '長崎']], 18151270196515515622: [['劲速', '威皮'], ['勁速', '威皮']], 18165474706192247599: [['莎夫特S', '贝飞特'], ['莎夫特 S', '貝飛特']], 18165532210160492589: [['义塔力RSX', '古罗帝'], ['義塔力 RSX', '古羅帝']], 18250738448383028753: [['V-STR', '亚班尼'], ['亞班尼 V-STR', '']], 18263578575133788730: [["'82灭世暴徒", '英庞提'], ["'82 滅世暴徒", '英奔堤']], 18275525933350971175: [["'70利雅塔", '威皮'], ["'70 力雅塔", '威皮']], 18278350164917156231: [['爆轰', '莫坎'], ['爆斯特', '默肯']], 18285239314727255157: [["'86蓝彻", '绝致'], ["'86 藍徹", '絕緻']], 18298361761764996396: [["'95恶人", '爱尼仕'], ["'95 惡人", '愛尼仕']]}
def head12(cover,eyes,accessory):
    for item in (cover,eyes,accessory):
        if item in GEAR12 and GEAR12[item][2]==0:
            kind,finish,_=GEAR12[item]
            return r6_color(finish)+kind
    return ''
def r6_status(s,data,now):
    if len(data)<41480 or not s.get("trackingActive"):return s
    fields=[data[j:j+64].split(b'\0',1)[0].decode('utf8','ignore') for j in range(40968,41480,64)]
    mask=s.get('recognition',0)
    tag,phase,top,layer,extra,cover,eyes,seen,model,variant,actorLow,actorHigh,groom,accessory=struct.unpack_from('<14I',data,40968+192)
    if tag==0x56573135:
        fields[3:6]=['','','']
        s['phase15']=phase
        s['seenSec15']=seen-1
        vehicle=MODELS15.get((variant<<32)|model)
        if mask&4 and vehicle:
            modelName,makeName=vehicle[1 if data[38256]&4 else 0]
            fields[6]='|'+makeName+'|'+modelName
        if mask&1:
            tw=bool(data[38256]&4)
            identity={0xfbf1dae41545b75d:'男性',0x6b13b6b43f959856:'女性'}.get((actorHigh<<32)|actorLow,'外貌已識別' if tw else '已知外貌')
            head=head12(cover,eyes,accessory)
            if not head and groom==0xc3705dc9:head='馬尾' if tw else '马尾'
            if tw:head=head.translate(str.maketrans('镜头蓝黄绿红银','鏡頭藍黃綠紅銀'))
            fields[0]=identity+'||'+head
        if mask&2:
            for code in (top,layer,extra):
                if code not in GEAR12:continue
                kind,finish,slot=GEAR12[code]
                if slot in (1,2) and not fields[slot]:fields[slot]=kind+'|'+finish
            if not fields[1] and not fields[2]:fields[1]='衣著已識別' if data[38256]&4 else '衣着已识别' 
    ids=['suspect_a','suspect_b']
    faces={f['subjectId']:f.copy() for f in s.get('appearances',[]) if now-f['updatedAt']<31}
    clothes={f['subjectId']:dict(f['parts']) for f in s.get('clothing',[])}
    sexmap={sex:k for k,f in faces.items() for sex in ('男性','女性') if sex in f['description']}
    paired=s.get('paired')
    if s.get('suspects',{}).get('state')=='split' and 0<=now-s['suspects']['updatedAt']<8:
        s['paired']=paired=False
        own=sexmap.get(fields[0].partition('|')[0])
        faces={k:v for k,v in faces.items() if k==own}
        clothes={k:v for k,v in clothes.items() if k==own}
        s.pop('suspects',None)
    for i in range(2 if paired else 1):
        face,top,bottom=fields[3*i:3*i+3]
        sex,_,hair=face.partition('|')
        hair,_,cover=hair.partition('|')
        sid=sexmap.get(sex)
        if not sid:
            if sexmap and paired and not sex:continue
            if sexmap and sex and sex not in sexmap:
                sid=next((k for k in ids if k not in sexmap.values()),None)
                if not sid:continue
            elif not paired and not sex and len(sexmap)==1:sid=next(iter(sexmap.values()))
            else:sid=ids[i]
        if sex:sexmap[sex]=sid
        if face and (i or mask&1):
            hue=r6_color(hair)
            label=faces.get(sid,{}).get('description',sex)
            if cover.endswith(('面罩','帽子','眼镜','眼鏡','头盔','頭盔','马尾','馬尾')):
                clothes.setdefault(sid,{})['headgear']=garment(cover,now)
            elif hue and '发' not in label:label+=' · '+hue+'头发'
            faces[sid]=dict(subjectId=sid,description=label,updatedAt=now)
        if i or mask&2:
            for k,text in [('top',top),('bottom',bottom)]:
                if text:
                    kind,_,finish=text.partition('|')
                    clothes.setdefault(sid,{})[k]=garment(r6_color(finish)+kind,now)
    if not mask&1:faces={k:v for k,v in faces.items() if paired and fields[3] and k==sexmap.get(fields[3].partition('|')[0])}
    covers={k:v['headgear'] for k,v in clothes.items() if 'headgear' in v and k in faces}
    if not mask&2:clothes={k:v for k,v in clothes.items() if paired and fields[4:6]!=['',''] and k==sexmap.get(fields[3].partition('|')[0])}
    for sid,part in covers.items():clothes.setdefault(sid,{})['headgear']=part
    s['appearances']=list(faces.values())
    s['clothing']=[dict(subjectId=k,parts=v) for k,v in clothes.items() if v]
    if not paired and len(faces)<2 and s.get('suspects',{}).get('state')=='multiple':s.pop('suspects',None)
    if not mask&4:
        if s.get('mobility',{}).get('mode')!='foot':s.pop('mobility',None)
    elif fields[6].count('|')==2:
        rgb,make,model=fields[6].split('|')
        if model:
            color=r6_paint(rgb)
            text=color+' '.join(filter(None,(make,model)))
            s['mobility']=dict(description=text,mode='car',model=model,colorKey=PAINT.get(color[:-1],''),updatedAt=now)
    phase=s.get('phase15',0)
    if phase:
        s.pop('displayLocation',None)
        s.pop('location',None)
    if fields[7] and (phase in (1,2,3,6) or (not phase and s.get('visual',{}).get('state')=='lost')):
        direction,_,rest=fields[7].partition('|')
        meters,_,street=rest.partition('|')
        if direction in tuple('01234567') and meters.isdigit():
            area=street.startswith('~')
            street=street[1:] if area else street
            label=street+('一带' if area else '附近') if street else ''
            offset=''
            if not phase and int(meters)>=20:
                offset=('北','东北','东','东南','南','西南','西','西北')[int(direction)]+'约'+meters+'米'
            place=' · '.join(filter(None,(label,offset)))
            if place:
                s['displayLocation']=dict(place=place,kind='incident' if phase in (1,2) else 'lastTracked',role={1:'incident',2:'visual'}.get(phase,'last_seen'),updatedAt=now)
    return s

class Police:
    def __init__(self):
        self.status={}
        self.entries={}
        self.intel={}
        self.parts={}
        self.people_log={}
        self.gender={}
        self.last_subject=None
        self.person_serial=0
        self.phase15=None
        self.vehicle_epoch=0

        self.point=None
        self.radio_until=0
        self.last=-100
    def person_report(self,uid,raw,text,now):
        # A ring entry can precede its caption. Rebuild the short history when
        # the English pronoun or Chinese ordinal arrives for the same audio ID.
        rows=[v for v in raw.splitlines() if v.startswith(("A|","C|"))]
        if not rows:return
        self.people_log[uid]=(rows,text,now)
        while len(self.people_log)>32:self.people_log.pop(next(iter(self.people_log)))
        self.parts.clear();self.gender.clear();self.last_subject=None
        self.status.pop("appearances",None);self.status.pop("clothing",None)
        for lines,caption,at in self.people_log.values():
            if now-at>31:continue
            for row in lines:
                f=row.split("|")
                if len(f)<3:continue
                label=f[1];desc=f[2]
                explicit={"嫌犯A":"a","衣着A":"a","嫌犯B":"b","衣着B":"b"}.get(label)
                ordinal="b" if re.search(r"第二(?:名|个|個)?(?:嫌犯|嫌疑人)|\b(?:suspect (?:number )?(?:two|2)|second suspect)\b",caption,re.I) else "a" if re.search(r"第一(?:名|个|個)?(?:嫌犯|嫌疑人)|\b(?:suspect (?:number )?(?:one|1)|first suspect)\b",caption,re.I) else None
                def gender(t):
                    female=re.search(r"女性|女子|女人|她|\b(?:she|her|woman|female)\b",t,re.I)
                    male=re.search(r"男性|男子|男人|他(?!们|們)|\b(?:he|his|him|man|male)\b",t,re.I)
                    return '女性' if female and not male else '男性' if male and not female else ''
                sex=gender(desc) or gender(caption)
                key=explicit or ordinal
                if not key and sex:
                    key=next((k for k,v in self.gender.items() if v==sex),None)
                    if not key:key='b' if 'a' in self.gender else 'a'
                if not key and self.last_subject and 0<=at-self.last_subject[1]<=8 and len(self.gender)<2:
                    key=self.last_subject[0]
                if not key:
                    if len(self.gender)>=2:continue
                    key='a'
                if sex:
                    if self.gender.get(key,sex)!=sex:self.parts.pop('suspect_'+key,None)
                    self.gender[key]=sex
                self.last_subject=(key,at)
                if sex and not gender(desc):
                    if not self.parts.get('suspect_'+key,{}).get('traits',{}).get('person'):
                        self.ingest('A|嫌犯'+key.upper()+'|'+sex,at,uid)
                f[1]=('嫌犯' if f[0]=='A' else '衣着')+key.upper()
                self.ingest('|'.join(f),at,uid)
    def ingest(self,raw,now,uid):
        for row in raw.splitlines():
            fields=row.split("|")
            if len(fields)<2:continue
            k=fields[0]
            v=fields[2] if len(fields)>2 else fields[1]
            if not v:continue
            fact=dict(updatedAt=now)
            s=self.status
            state={"目视追捕":"visual","重新目视":"regained","失去目视":"lost","接到报案":"reported","疑似发现":"suspected"}.get(v)
            if k in ("V","W") and state:
                prior=s.get("visual",{})
                if state in ("reported","suspected") and prior.get("state") in ("visual","regained","lost") and 0<=now-prior["updatedAt"]<15:
                    continue
                s["visual"]=dict(fact,state=state)
            elif k=="S":
                state={"搜寻中":"active","已下达搜索指令":"ordered","已请求搜索":"ordered","已下达撤回指令":"standdown"}.get(v)
                if state:s["search"]=dict(fact,state=state)
            elif k=="L":s["location"]=dict(fact,place=v,kind="deployment" if fields[1]=="警力部署点" else "known")
            elif k=="T":s["threat"]=dict(fact,label=v,certainty=fields[3] if len(fields)>3 else "")
            elif k=="M":
                old=s.get("mobility")
                if self.vehicle_epoch:
                    if "徒步" in v:continue
                    if old and old.get("mode")=="car" and old["description"] not in ("车辆","未知车辆"):
                        if v in ("车辆","未知车辆") or (v=="卡车" and old["description"].endswith("皮卡")):
                            continue
                s["mobility"]=vehicle_fact(v,now,old)
            elif k in ("A","C"):
                label=fields[1] if len(fields)>2 else ""
                sid={"嫌犯A":"suspect_a","嫌犯B":"suspect_b","衣着A":"suspect_a","衣着B":"suspect_b"}.get(label,"suspect_single")
                merge_facts(self.parts.setdefault(sid,{}),k,v,now)
                faces=[];garments=[]
                for person,entries in self.parts.items():
                    if person=="suspect_single" and "suspect_a" in self.parts and "suspect_b" in self.parts:continue
                    desc,when=entries.get("A",("",0))
                    extra,at=entries.get("extra",("",0))
                    if extra:
                        desc=" · ".join(filter(None,(desc,extra)))
                        when=max(when,at)
                    clothes=entries.get("clothes")
                    if clothes:garments.append(dict(subjectId=person,parts=dict(clothes)))
                    if desc:faces.append(dict(subjectId=person,description=desc,updatedAt=when))
                s["clothing"]=garments
                s["appearances"]=faces
            elif k=="K":s["tracker"]=dict(fact,label=v,active="丢失" not in v)
            elif k=="X":s["suspects"]=dict(fact,label=v,state="split" if "分散" in v else "multiple" if "多" in v else "identified" if "确认" in v else "")
            elif k=="E":s["majorEvent"]=dict(fact,label=v)
            elif k=="D":
                result=deployment(v)
                if not result:continue
                unit,stage=result
                s["deployments"]=[d for d in s.get("deployments",[]) if d["unit"]!=unit and now-d["updatedAt"]<25]+[dict(fact,unit=unit,label=v,stage=stage,assetId=uid)]
    def sync_law(self,packet,now):
        # The reserved word is zero on older PF11 senders.
        live=bool(packet&4)
        self.status["paired"]=live and bool(packet & (1<<18))
        self.status["pursuit"]=live and (packet&3)==2 and bool(packet & (1<<19))
        packet &= 0x3ffff
        track=(packet&3) if live else 0
        s=self.status
        visual=s.get("visual",{})
        if track==1:
            if visual.get("state")!="lost" or not visual.get("native"):
                s["visual"]=dict(state="lost",native=True,updatedAt=now)
        elif visual.get("native") or (track==2 and visual.get("state")=="lost"):
            s.pop("visual",None)
        s["trackingActive"]=live
        s["tracked"]=track==2

        distance=(packet>>6)&4095
        if not live or not distance:
            self.point=None
        elif not self.point or self.point["packet"]!=(packet>>3):
            meters=(distance-1)*10
            bearing=("北","东北","东","东南","南","西南","西","西北")[(packet>>3)&7]
            value="附近" if meters<20 else "%s约%d米"%(bearing,meters)
            self.point=dict(packet=packet>>3,place=value,kind="incident",role="incident",updatedAt=now)
        loc=s.get("location")
        if self.point and (not loc or (loc.get("kind")!="deployment" and now-loc["updatedAt"]>15)):
            s["displayLocation"]=self.point
        else:
            s.pop("displayLocation",None)
    def read(self,data,now):
        x,y,size,lang,opacity,on=struct.unpack_from("<6I",data,24836)
        if not on:self.__init__();return {}
        if now-self.last>31 and not self.status.get("trackingActive"):self.__init__()
        packet=struct.unpack_from("<I",data,40964)[0] if len(data)>=40968 else 0
        epoch=packet>>20 if packet&4 else 0
        if self.status.get('paired') and not packet&(1<<18) or self.status.get('trackingActive') and not packet&4:
            self.parts.clear();self.people_log.clear();self.gender.clear()
            for key in ('appearances','clothing','suspects'):self.status.pop(key,None)
            if not packet&4:self.status.pop('mobility',None)
        if self.vehicle_epoch!=epoch:
            self.status.pop("mobility",None)
            self.vehicle_epoch=epoch
        if self.radio_until and now>=self.radio_until:
            keep_car=self.status.get("mobility") if epoch else None
            self.parts.clear();self.people_log.clear();self.gender.clear()
            self.status.clear()
            if keep_car:self.status["mobility"]=keep_car
            self.radio_until=0
        self.last=now
        calls=[]
        keep={}
        queued=set()
        contexts={}
        for j in range(3):
            pos=24860+4432*j
            aid=struct.unpack_from("<Q",data,pos)[0]
            if aid:contexts[str(aid)]=" ".join(data[k:k+2048].split(b'\0',1)[0].decode('utf8','replace') for k in (pos+16,pos+2064))
        if len(data)>=40960:
            events=[]
            for i in range(8):
                start=38272+336*i
                seq,ident=struct.unpack_from("<QQ",data,start)
                if not seq:continue
                queued.add(str(ident))
                if seq>self.person_serial:events.append((seq,ident,start))
            if events:self.radio_until=now+31
            for seq,ident,start in sorted(events):
                raw=data[start+16:start+336].split(b'\0',1)[0].decode('utf8','replace')
                self.person_report(str(ident),raw,contexts.get(str(ident),""),now)
                self.person_serial=seq
                log("PF9 person event=%d faces=%d clothes=%d"%(seq,len(self.status.get("appearances",[])),len(self.status.get("clothing",[]))))
        for i in range(3):
            start=24860+4432*i
            ident,kind,role=struct.unpack_from("<QII",data,start)
            if not ident:continue
            self.radio_until=now+31
            uid=str(ident)
            at=self.entries.get(uid,now)
            keep[uid]=at
            def get(off,n=2048):
                return data[start+16+off:start+16+off+n].split(b'\0',1)[0].decode("utf8","replace")
            zh,en=get(0),get(2048)
            intel=get(4096,320)
            if uid in self.people_log and contexts[uid].strip() and self.people_log[uid][1]!=contexts[uid]:
                rows,_,at0=self.people_log[uid]
                self.person_report(uid,"\n".join(rows),contexts[uid],now)
            if intel and self.intel.get(uid)!=intel:
                if uid not in queued:self.person_report(uid,intel,contexts[uid],now)
                self.ingest("\n".join(row for row in intel.splitlines() if not row.startswith(("A|","C|"))),now,uid)
                self.intel[uid]=intel
            text=(en or zh) if lang==2 else (zh or en)
            who={1:"dispatcher",2:"officer",3:"air_dispatch",4:"military"}.get(role,{2:"dispatcher",3:"air_dispatch",1:"officer",5:"officer"}.get(kind,""))
            if text:calls.append(dict(audioId=uid,identity=uid,updatedAt=at,speakerRole=who,visible=True,
                provisional=False,stableText=text,text=text,sourceText=en if lang==0 and en!=text else ""))
        mask=struct.unpack_from("<I",data,40960)[0] if len(data)>=40968 else 0
        if mask!=self.status.get("recognition",0):log("PF10 mask=%d"%mask)
        if mask and mask<=7:
            self.status["recognition"]=mask
        else:
            self.status.pop("recognition",None)
        self.sync_law(packet,now)
        self.entries=keep
        self.intel={k:v for k,v in self.intel.items() if k in keep}
        rx,ry=struct.unpack_from("<II",data,38156)
        decoded15=r6_status(self.status.copy(),data,now)
        if decoded15.get('phase15'):
            phase15=decoded15['phase15']
            if getattr(self,'phase15',None)!=phase15:
                self.phase15=phase15
                self.entered15=now
            decoded15['entered15']=self.entered15
        return dict(rx=rx,ry=ry,voiceSize=struct.unpack_from("<I",data,38168)[0],status=decoded15,captions=calls,x=x,y=y,size=size,opacity=opacity,live=True)

def spectrum_config(data):
    if len(data)>=41488:
        mode,color,opacity,brightness,rgb=struct.unpack_from("<4BI",data,41480)
        if mode<=4 and color<=9 and opacity<=100 and brightness<=150 and rgb<=0xffffff:
            return (mode,color,opacity,brightness,rgb)
    return (0,0,100,100,0xffffff)

def live_model_key(data,v):
    # The current flags, not padding or inactive packet slots, define the model.
    # Keep cue timing except the cursor, which is delivered separately.
    a,b=bool(v[17]),bool(v[18])
    cast,song=data[8408],data[8416]
    return (data[38256],data[40:68],a,b,data[76:84] if a or b else None,
            data[84:4180] if a else None,data[4180:8276] if b else None,
            data[8292:8308] if a or b else None,data[8408:8428],
            data[8308:8336] if cast else None,data[8428:12524] if cast else None,
            data[8336:8396] if song else None,
            data[12524:24824] if song==1 else None,data[24828:24836] if song else None)

def live_police_key(data):
    return (data[24836:38172],data[38272:41480]) if data[24856] else ()

def unpack_scene(data,v,music,editing=False):
    x=struct.unpack_from("<34I",data,8292)
    def channel(row):
        return dict(x=row[0],y=row[1],size=row[2],opacity=row[4],color="#%06x"%row[5])
    def line(offset,lang):
        zh,en=(data[j:j+2048].split(b'\0',1)[0].decode("utf8","replace") for j in (offset,offset+2048))
        if editing and data[38256]&2 and zh in ("咱们从海边那条路走吧。","你正在收听午夜电台。","晚风吹过长街","让霓虹带我回家","沿海岸一路向南"):
            zh=zh.translate(_TW_SAMPLE)
        return dict(main=(en or zh) if lang==2 else (zh or en),
                    second=en if lang==0 and zh and en!=zh else "")
    d=channel((v[10],v[11],v[12],v[13],v[15],v[14]))
    english=v[13]==2
    for i,name in enumerate(("first","other")):
        if not v[17+i]:continue
        cap=line(84+4096*i,v[13])
        npc=x[i]==0
        def letter(n):return chr(n) if 65<=n<=90 else ""
        suffix=letter(v[19+i]) or ("B" if i else "A")
        if letter(x[2+i]):suffix+="/"+letter(x[2+i])
        ui_tw=bool(data[38256]&4)
        role=("NPC " if npc else "Officer ") if english else ("路人" if npc else ("警員" if ui_tw else "警员"))
        cap.update(prefix=role+suffix+(": " if english else "："),tint="#F38DBD" if npc else "#8FB8FF")
        d[name]=cap
    if x[29]:
        b=channel(x[5:11])
        cap=line(8428,x[8])
        cap["prefix"]=(("Podcast: " if x[4] else "Radio: ") if x[8]==2 else ("播客：" if x[4] else ("電台：" if data[38256]&4 else "电台：")))
        cap["tint"]="#F38DBD"
        b["line"]=cap
        d["cast"]=b
    if x[31]:
        s=channel(x[11:17])
        title,artist=next((music[k] for k in x[17:26] if k and k in music),("Radio",""))
        if x[33]==2:title,artist="Midnight Drive","Vice City Radio"
        intro=x[31]==2
        if intro and not any(k and k in music for k in x[17:26]):return d
        rows=[] if intro else [line(8428+4096*i,x[14]) if x[29+i] else dict(main="",second="") for i in (1,2,3)]
        idx,start,end,pos,nxt,addr=struct.unpack_from("<6I",data,24812)
        if intro:idx=-1
        cues=[]
        for offset,row in enumerate(rows,-1):
            if not row["main"]:continue
            cues.append(dict(index=idx+offset,original=row["second"] or row["main"],translation=row["main"],
                startSeconds=(start if offset==0 else nxt if offset>0 else 0)/1000,
                endSeconds=(end if offset==0 else start if offset<0 else nxt)/1000))
        s.update(mode=2 if x[14]==0 else 0,music=dict(title=title or "Radio",artist=artist,
            currentIndex=idx,positionSeconds=pos/1000,cues=cues,audioId=f"{x[17]}:{addr}"))
        d["song"]=s
    if editing and not data[38192]:
        tab=data[38184]
        if tab in (0,3,4):
            target=d if tab==0 else d.get("cast" if tab==3 else "song",{})
            target["opacity"]=0
    return d

class LifetimeGuard:
    """Wait on our own parent handle, independently of Qt frame delivery."""
    def __init__(self, parent, wait, fields):
        import threading
        self.finished=threading.Event()
        self.worker=threading.Thread(target=self._run,args=(parent,wait,fields),
                                     daemon=True,name="ViceWaveLifetime")
        self.worker.start()

    def _run(self,parent,wait,fields):
        while not self.finished.is_set():
            status=wait(parent,250)
            if self.finished.is_set():return
            if status==258 and not fields[1]:continue
            # PF11 normally exits cooperatively. A hung UI cannot process quit().
            if self.finished.wait(1.8):return
            reason="parent-exit" if status==0 else "stop" if status==258 else "parent-wait-failed"
            log("Alpha13 guard forced self-exit reason="+reason)
            os._exit(73)

    def close(self):
        self.finished.set()
        self.worker.join()

def icons(buf):
    # 232 x 32 pixels, RGB, bottom-right origin of the 5 standard slots.
    seen=0
    for cx in (208,162,116,70,24):
        def white(dx,dy):
            i=((16+dy)*232+cx+dx)*3
            return min(buf[i:i+3])>155
        def hits(points):
            return sum(white(x,y) for x,y in points)
        red=0
        for dx,dy in ((-12,-6),(-9,-10),(0,-13),(9,-10),(12,-6),(12,5),(7,11),(-7,11),(-12,5)):
            i=((16+dy)*232+cx+dx)*3
            r,g,b=buf[i:i+3]
            red+=r>65 and r>g+33 and r>b+33
        if red<6:continue
        # Two separate heads or a solid horizontal barrel plus a lower-left grip.
        if hits([(-4,-4),(-2,-3),(-2,-1),(5,-8),(6,-6),(7,-5),(-3,6)])>=6 and hits([(2,-7),(3,-4),(0,-9),(-7,-8),(-8,2),(0,3)])<=1:seen|=1
        if hits([(-7,-5),(0,-5),(6,-5),(9,-5),(-5,-1),(-7,4),(-8,5)])>=6 and hits([(0,-1),(5,3),(6,5),(0,5),(4,5),(8,0)])<=1:seen|=2
    return seen

def decorate15(scene,bits,now,tw=False):
    """Render only confirmed HUD flags. Never create a second identity."""
    if not scene.get('live') or not scene.get('status'):return scene
    s=scene['status']
    if s.get('phase15') not in (1,2,3,5,6):return scene
    s['paired']=bool(bits&1)
    if bits&2:s['threat']={'label':'確認持械' if tw else '确认持械','updatedAt':now,'certainty':'confirmed'}
    else:s.pop('threat',None)
    return scene

# Test 15: optional game HUD reader. All GDI work and diagnostics run off the UI thread.
class Hud15:
    def __init__(self,valid,placement,read=None,clock=time.perf_counter):
        import threading
        self.valid=valid;self.placement=placement;self.clock=clock
        self.read=read or self.capture
        self.enabled=True;self.epoch=0;self.target=0;self.next=0.;self.result=(0,0.,0)
        self.event=threading.Event();self.thread=None;self.request=None;self.dead=False
        self.history=[];self.busy=False
    def reset(self):
        if self.target:
            self.epoch+=1;self.target=0;self.result=(0,0.,0)
    def stop(self):
        self.reset();self.dead=True;self.event.set()
        if self.thread:self.thread.join(.12)
    def poll(self,target,stamp,pos,phase):
        if not self.enabled or self.dead or not target or phase not in (1,2,3,5,6) or pos[2:]!=(2560,1440):
            self.reset();return 0
        if target!=self.target:self.reset();self.target=target
        now=self.clock()
        if now>=self.next and not self.busy:
            self.next=now+.334
            if self.thread is None:
                import threading
                self.thread=threading.Thread(target=self.loop,daemon=True,name="VW-HUD15")
                self.thread.start()
            self.request=(self.epoch,target,stamp,pos,now);self.busy=True;self.event.set()
        e,at,bits=self.result
        return bits if e==self.epoch and now-at<.85 else 0
    def loop(self):
        epoch=-1;last=-10.;slow=0;start=-10.;strikes=0
        while True:
            self.event.wait();self.event.clear()
            if self.dead:return
            try:
                e,target,stamp,pos,queued=self.request
                now=self.clock()
                if e!=self.epoch or now-queued>.10 or now-start<1/3:continue
                if e!=epoch or now-last>.85:
                    self.history=[];epoch=e
                if not self.valid(target,stamp) or self.placement(target)!=pos:continue
                start=self.clock()
                buf=self.read(target,stamp,pos)
                end=self.clock()
                if e!=self.epoch or self.dead:continue
                ok=buf is not None and self.valid(target,stamp) and self.placement(target)==pos
                raw=icons(buf) if ok else 0
                done=self.clock()
                blank=not ok or not any(buf)
                del buf
                if not ok:self.history=[]
                self.history=(self.history+[raw])[-3:]
                bits=sum(b for b in (1,2) if sum(bool(x&b) for x in self.history)>=2)
                self.result=(e,done,bits);last=done
                us=int((end-start)*1e6);detect=int((done-end)*1e6)
                slow=slow+1 if us>16000 else 0
                self.record(target,us,detect,blank,raw,bits)
                if us>100000 or slow>=3:
                    strikes+=1;slow=0
                    self.history=[];self.result=(0,0.,0)
                    if strikes==1 and us<250000:
                        self.next=done+3.0
                        log('HUD15.1 slow read: cooling down for 3 seconds')
                        continue
                    self.enabled=False;log('HUD15.1 stopped: slow read');return
            except Exception as err:
                self.enabled=False;log('HUD15.1 stopped: '+type(err).__name__);return
            finally:self.busy=False
    def record(self,target,us,detect,blank,raw,bits):
        if not hasattr(self,'path'):
            path=LOG.parent/'VWCoreProbe';path.mkdir(exist_ok=True)
            self.path=path/('hud15_4-%d-%d.csv'%(os.getpid(),int(self.clock()*1000)))
            self.path.write_text('wall_ms,capture_us,classification_us,blank,raw_bits,stable_bits\n',encoding='ascii')
            self.count=0
        if self.count<21600:
            with self.path.open('a',encoding='ascii') as f:
                f.write('%d,%d,%d,%d,%d,%d\n'%(int(C.windll.kernel32.GetTickCount()&0xffffffff),us,detect,blank,raw,bits))
            self.count+=1
    def capture(self,target,stamp,pos):
        # 232 x 32 pixels, 24-bit top-down DIB. No full-frame intermediate.
        if not hasattr(self,'api'):
            self.api=self.bind_api()
        get,release,make,free,dib,select,delete,blt,flush,header,H=self.api
        bits=H();src=get(None);dc=bmp=old=None
        if not src:return None
        try:
            dc=make(src)
            if not dc:return None
            bmp=dib(src,header,0,C.byref(bits),None,0)
            if not bmp or not bits.value:return None
            old=select(dc,bmp)
            if not old or old==H(-1).value:return None
            if self.dead or self.target!=target or not self.valid(target,stamp) or self.placement(target)!=pos:return None
            if not blt(dc,0,0,232,32,src,pos[0]+2292,pos[1]+92,0x00CC0020) or not flush():return None
            rgb=bytearray(C.string_at(bits,232*32*3))
            rgb[::3],rgb[2::3]=rgb[2::3],rgb[::3]
            return rgb
        finally:
            if old and dc:select(dc,old)
            if bmp:delete(bmp)
            if dc:free(dc)
            release(None,src)

    def bind_api(self):
        import ctypes.wintypes as W
        u=C.WinDLL('user32');g=C.WinDLL('gdi32');H=C.c_void_p;I=C.c_int
        def bind(lib,name,rest,*args):
            f=getattr(lib,name);f.restype=rest;f.argtypes=args;return f
        get=bind(u,'GetDC',H,H);release=bind(u,'ReleaseDC',I,H,H)
        make=bind(g,'CreateCompatibleDC',H,H);free=bind(g,'DeleteDC',I,H)
        dib=bind(g,'CreateDIBSection',H,H,H,I,C.POINTER(H),H,I)
        select=bind(g,'SelectObject',H,H,H);delete=bind(g,'DeleteObject',I,H)
        blt=bind(g,'BitBlt',I,H,I,I,I,I,H,I,I,W.DWORD)
        flush=bind(g,'GdiFlush',I)
        header=C.create_string_buffer(struct.pack('<IiiHHIIiiII',40,232,-32,1,24,0,0,0,0,0,0))
        return get,release,make,free,dib,select,delete,blt,flush,header,H

def main():
    from ctypes import wintypes as W
    if sys.argv[1:]==["--check"]:
        from PySide6.QtCore import QUrl,QObject as CQObject
        from PySide6.QtGui import QGuiApplication
        from PySide6.QtQuick import QQuickView
        app=QGuiApplication(["ViceWave"])
        view=QQuickView()
        view.setSource(QUrl.fromLocalFile(str(BASE/"Overlay15_4.qml")))
        item=view.rootObject()
        if not item: raise RuntimeError(str(view.errors()))
        view.resize(1920,1080)
        item.setProperty("clock",4.5)
        item.setProperty("policeData",samples(4500))
        item.setProperty("route",3)
        app.processEvents()
        if not item.findChild(CQObject,"policeOverlay"):
            raise RuntimeError("Police QML not instantiated")
        sys.path.append(str(BASE))
        from detect import Detector
        if sys.platform=="win32":Detector()
        item.setProperty("dialogue",dict(first=dict(main="测试",second="Test",prefix="路人A：",tint="#F38DBD"),x=50,y=89,size=27,opacity=100,color="#ffffff"))
        item.setProperty("obstacle",[0,.8,1,.2])
        item.setProperty("route",1)
        app.processEvents()
        item.setProperty("dialogue",dict(x=50,y=89,size=27,opacity=100,color="#ffffff",
            song=dict(x=87,y=49,size=27,mode=2,opacity=100,music=dict(audioId="test",currentIndex=1,
                title="Test",artist="Preview",positionSeconds=0,cues=[dict(index=1,startSeconds=0,
                endSeconds=3,translation="测试",original="Test")]))))
        for _ in range(4):app.processEvents()
        lyric=item.findChild(CQObject,"radioLyricsOverlay")
        if not lyric or lyric.property("currentCueIndex")!=1:raise RuntimeError("Lyrics QML unavailable")
        item.setProperty("route",2)
        app.processEvents()
        if not item.findChild(CQObject,"layoutPanel") or not item.findChild(CQObject,"keyGuide") or not item.findChild(CQObject,"startupHint"):
            raise RuntimeError("HUD guide unavailable")
        log("self-test passed")
        return
    name,pid=sys.argv[1],int(sys.argv[2])
    packet_bytes=41488 if "--spectrum1" in sys.argv[3:] else 41480
    kernel=C.WinDLL("kernel32",use_last_error=True)
    user=C.WinDLL("user32",use_last_error=True)
    def api(dll,n,r,*args):
        f=getattr(dll,n); f.restype=r; f.argtypes=args; return f
    H=C.c_void_p; D=W.DWORD; B=W.BOOL; I=C.c_int
    parent=api(kernel,"OpenProcess",H,D,B,D)(0x100000,False,pid)
    mapping=api(kernel,"OpenFileMappingW",H,D,B,W.LPCWSTR)(6,False,name)
    if not parent or not mapping: raise C.WinError(C.get_last_error())
    base=api(kernel,"MapViewOfFile",H,H,D,D,D,C.c_size_t)(mapping,6,0,0,packet_bytes)
    if not base: raise C.WinError(C.get_last_error())
    fields=(C.c_uint32*21).from_address(base)
    wait=api(kernel,"WaitForSingleObject",D,H,D)
    guard=LifetimeGuard(parent,wait,fields)
    from PySide6.QtCore import Qt,QTimer,QUrl,qInstallMessageHandler,QObject as CQObject
    from PySide6.QtGui import QGuiApplication,QColor,QSurfaceFormat
    from PySide6.QtQuick import QQuickView
    ticks=api(kernel,"GetTickCount",D)
    foreground=api(user,"GetForegroundWindow",H)
    owner=api(user,"GetWindowThreadProcessId",D,H,C.POINTER(D))
    client=api(user,"GetClientRect",B,H,C.POINTER(W.RECT))
    origin=api(user,"ClientToScreen",B,H,C.POINTER(W.POINT))
    iconic=api(user,"IsIconic",B,H)
    move=api(user,"SetWindowPos",B,H,H,I,I,I,I,D)
    outer=api(user,"GetWindowRect",B,H,C.POINTER(W.RECT))
    if hasattr(user,"SetProcessDpiAwarenessContext"):
        api(user,"SetProcessDpiAwarenessContext",B,H)(-4)
    qInstallMessageHandler(lambda typ,ctx,msg: log(msg))
    app=QGuiApplication(["ViceWave"])
    app.setQuitOnLastWindowClosed(False)
    fmt=QSurfaceFormat();fmt.setAlphaBufferSize(8)
    view=QQuickView()
    app.setApplicationName("ViceWave")
    app.setApplicationDisplayName("ViceWave · 罪城声浪")
    view.setTitle("ViceWave · 罪城声浪")
    view.setFormat(fmt)
    view.setFlags(Qt.Tool|Qt.FramelessWindowHint|Qt.WindowStaysOnTopHint|Qt.WindowTransparentForInput|Qt.WindowDoesNotAcceptFocus|Qt.NoDropShadowWindowHint)
    view.setColor(QColor("transparent"))
    view.setResizeMode(QQuickView.SizeRootObjectToView)
    view.setSource(QUrl.fromLocalFile(str(BASE/"Overlay15_4.qml")))
    root=view.rootObject()
    if not root: raise RuntimeError(str(view.errors()))
    hwnd=int(view.winId())
    # On Windows a static layered surface can coalesce scene-only repaints.
    # Ask Windows to repaint a small area of our own window before hiding it.
    invalidate=api(user,"InvalidateRect",B,H,C.POINTER(W.RECT),B)
    probe_box=W.RECT(0,0,8,8)
    native_surface=app.platformName()=="windows"
    # Build the already loaded HUD font's glyph cache while no surface is shown.
    # Do not warm fonts after a display request has arrived.
    def warm_font():
        if fields[1] or fields[8] or view.isVisible():return
        started=time.perf_counter()
        try:
            from PySide6.QtGui import QFont,QFontMetrics
            face=QFont(root.property("warmFamily") or "Source Han Sans SC")
            face.setPixelSize(27)
            QFontMetrics(face).horizontalAdvance("字幕 电台 歌词 0123456789")
            log("A16R1 font_ms=%.1f"%((time.perf_counter()-started)*1000))
        except Exception as exc:
            log("A16R1 font skipped "+str(exc))
    QTimer.singleShot(60,warm_font)
    from collections import deque
    swaps=deque(maxlen=1200)
    perf_route=0
    perf_start=perf_peak=0.
    preview_key=None
    cycle_sec=0
    # No payload or animation while the window is waiting to be retired.
    blank_until=blank_timeout=0.
    blank_frame=0
    stage_after=time.monotonic()+.12
    stage_attempted=False
    staged_rect=None
    staged_target=0
    presented_at=None
    open_at=None
    last_catchup=-10.
    last_notice_gap=-10.
    last_swap=last_probe=0.0
    frames=0
    # One queued GUI slot. Never call Python directly on the render thread.
    from PySide6.QtCore import Slot
    class Presentation(CQObject):
        @Slot()
        def swapped(self):
            nonlocal frames,last_swap,presented_at,open_at
            nonlocal pending_redraw,last_music_response
            last_swap=time.monotonic()
            frames+=1
            swaps.append(time.perf_counter())
            if pending_redraw is not None:
                first,stamp,idx=pending_redraw
                pending_redraw=None
                if route==1 and live_song and last_swap-last_music_response>=2:
                    last_music_response=last_swap
                    log("A18R4 music swap wall32=%d cue=%d next_cue=%d gap_ms=%.1f after_request_ms=%.1f"%
                        (ticks(),idx,song_cue,1000*(last_swap-stamp),1000*(last_swap-first)))
            if open_at is not None and route and frames>=ready:
                start,tag=open_at
                open_at=None
                gap=(time.perf_counter()-start)*1000
                if tag=="first" or gap>=85:
                    log("R3 presented kind=%s wall32=%d latency_ms=%.1f"%(tag,ticks(),gap))
            if presented_at is not None and route:
                resume=presented_at
                presented_at=None
                log("R3 resumed wall32=%d next_swap_ms=%.1f"%(ticks(),1000*(time.perf_counter()-resume)))
    presentation=Presentation(view)
    view.frameSwapped.connect(presentation.swapped,Qt.QueuedConnection)
    view.sceneGraphError.connect(lambda code,msg: log("R4 scene graph "+str(msg)),Qt.QueuedConnection)
    waiting=None
    reshown=False
    last_dirty=-10.
    # A missed music frame gets a light redraw before entering the normal watchdog.
    last_music_probe=-10.
    live_song=False
    motion_active=True
    last_spectrum=None
    song_clock=-1
    song_cue=-1
    last_music_report=-10.
    pending_redraw=None
    last_music_response=-10.
    def nudge():
        root.setProperty("presentProbe",not root.property("presentProbe"))
        view.update()
        view.requestUpdate()
    def monitor(ts):
        nonlocal waiting,reshown,last_probe,ready,rect
        nonlocal last_dirty,last_music_probe,last_music_report,pending_redraw
        if route!=1 or not live_song or not motion_active:pending_redraw=None
        if route==1 and live_song and motion_active and frames>=ready and view.isExposed():
            # The visible playing divider normally updates every 42 ms. Recover
            # after three missed intervals, still bounded to four requests/s.
            if ts-last_swap>=.135 and ts-last_music_probe>=.25:
                if pending_redraw is None:pending_redraw=(ts,last_swap,song_cue)
                last_music_probe=ts
                nudge()
                if ts-last_music_report>=2:
                    last_music_report=ts
                    log("A16R2 music redraw wall32=%d cue=%d cursor=%d age_ms=%d frame=%d"%(ticks(),song_cue,song_clock,1000*(ts-last_swap),frames))
        exposed=view.isExposed()
        if exposed and frames>=ready and ts-last_swap<1.5:
            if waiting is not None and ts-waiting>=.45:
                log("R4 presented after %.2fs route=%d frame=%d"%(ts-waiting,route,frames))
            waiting=None
            reshown=False
            return True
        if waiting is None:
            waiting=ts
            last_probe=ts-1
        delay=ts-waiting
        # Software Qt may coalesce update() if the scene is unchanged.
        # Never acknowledge on this request: require a real frameSwapped.
        if exposed and delay>=.14 and ts-last_dirty>=.50:
            last_dirty=ts
            nudge()
            if native_surface and hwnd and view.isVisible():
                invalidate(hwnd,C.byref(probe_box),False)
        if delay>=1.2 and not reshown:
            # Revalidate target and placement on next tick before showing again.
            log("R4 re-expose route=%d visible=%s exposed=%s frame=%d music=%d wall32=%d"%(route,view.isVisible(),exposed,frames,live_song,ticks()))
            reshown=True
            ready=frames+1
            fields[3]=0
            view.hide()
            rect=None
            return False
        if ts-last_probe>=.75:
            last_probe=ts
            view.update()
            if delay>=.45:
                log("R4 probe route=%d exposed=%s waiting=%.2f frame=%d"%(route,exposed,delay,frames))
        return False
    sys.path.append(str(BASE))
    from detect import Detector, BackgroundDetector
    music=load_music(BASE.parent/"music.vsmd")
    detector=BackgroundDetector(Detector()) if (BASE/"AutoDetect.on").is_file() else None
    police=Police()
    police_key=None
    previous_box=None
    epoch=time.monotonic()
    rect=None; key=None; route=0; ready=0; last_ms=0
    # A published sequence protects both the header and the immutable payload.
    # Never cache the mutable heartbeat, acknowledge flag or stop flag.
    cache_seq=None
    cache_data=None
    cache_model=cache_police=None
    def clear():
        hud15_4.reset()
        nonlocal route,rect,key,blank_until,open_at,presented_at,pending_redraw
        pending_redraw=None
        nonlocal cache_seq,cache_data,cache_model,cache_police
        fields[3]=0
        if route==2:log("PF8 F1 clear foreground=%s visible=%s"%(foreground(),view.isVisible()))
        if route or view.isVisible():
            root.setProperty("route",0)
            root.setProperty("hint",False)
            view.hide()
        route=0; rect=None; key=None;blank_until=0
        open_at=presented_at=None
        cache_seq=cache_data=cache_model=cache_police=None
    def target_ok(target,stamp):
        opid=D()
        return (target and foreground()==target and not iconic(target) and
                ((ticks()-stamp)&0xffffffff)<=450 and
                owner(target,C.byref(opid)) and opid.value==pid)
    def placement(target):
        r=W.RECT();pt=W.POINT()
        if not client(target,C.byref(r)) or not origin(target,C.byref(pt)) or min(r.right,r.bottom)<32:return None
        return (pt.x,pt.y,r.right,r.bottom)
    hud15_4=Hud15(target_ok,placement)
    def stage(target,stamp,seq):
        nonlocal stage_attempted,staged_rect,staged_target
        if not target_ok(target,stamp):return
        pos=placement(target)
        if not pos or fields[1] or fields[8] or fields[0]!=seq or view.isVisible() or wait(parent,0)!=258:return
        stage_attempted=True
        # Only our already-created hidden HWND. No show, z-order change, focus,
        # packet acknowledgement, synthetic scene or visible pre-roll.
        start=time.perf_counter()
        # On this Windows Qt backend a client smaller or larger than the screen
        # can otherwise defer device creation until exposure. Stage once at the
        # monitor's physical bounds while still hidden, then fit the client.
        class MonitorInfo(C.Structure):
            _fields_=[("size",D),("screen",W.RECT),("work",W.RECT),("flags",D)]
        info=MonitorInfo()
        info.size=C.sizeof(info)
        x,y,w,h=pos
        area=W.RECT(x,y,x+w,y+h)
        monitor=api(user,"MonitorFromRect",H,C.POINTER(W.RECT),D)(C.byref(area),2)
        bounds=api(user,"GetMonitorInfoW",B,H,C.POINTER(MonitorInfo))
        flags=0x0010|0x0200|0x0004
        if monitor and bounds(monitor,C.byref(info)):
            screen=info.screen
            size=(screen.left,screen.top,screen.right-screen.left,screen.bottom-screen.top)
            if size!=pos and 0<size[2]*size[3]<=3840*2160:
                move(hwnd,None,*size,flags)
        if fields[1] or view.isVisible():return
        ok=move(hwnd,None,*pos,flags)
        if ok and not view.isVisible():
            staged_rect=pos;staged_target=target
        log("R3 stage wall32=%d hidden=%d ok=%d cost_ms=%.1f backend=%s"%(ticks(),not view.isVisible(),bool(ok),1000*(time.perf_counter()-start),view.rendererInterface().graphicsApi()))
    def geometry_matches(pos):
        rr=W.RECT()
        return outer(hwnd,C.byref(rr)) and (rr.left,rr.top,rr.right-rr.left,rr.bottom-rr.top)==pos
    def idle(seq):
        hud15_4.reset()
        nonlocal route,key,blank_until,blank_frame,blank_timeout,idle_since,slow_poll
        nonlocal open_at,presented_at,cache_seq,cache_data,cache_model,cache_police
        now=time.monotonic()
        visible=view.isVisible()
        prepare=native_surface and first_show and not stage_attempted and stage_after<=now<stage_after+30
        if visible or prepare:
            owner_pid,lo,hi,stamp=fields[4:8]
            target=lo+(hi<<32)
            if seq!=fields[0] or fields[8]:return
        elif seq!=fields[0]:return
        fields[3]=0;fields[2]=ticks()
        if idle_since is None:idle_since=now
        if visible:
            if owner_pid!=pid or not target_ok(target,stamp):
                clear();return
            if route:
                editor=route==2
                # Submit actual transparency. Reuse the surface only on a short
                # foreground gap and require a real blank swap before lingering.
                root.setVisible(False)
                root.setProperty("route",0)
                root.setProperty("hint",False)
                route=0;key=None;open_at=presented_at=None
                cache_seq=cache_data=cache_model=cache_police=None
                blank_frame=frames+1
                blank_timeout=now+.12
                blank_until=now+(1.50 if editor else 1.00)
                view.update();view.requestUpdate()
                if editor:log("PF8 F1 close: clearing surface")
            if now>=blank_until or (now>=blank_timeout and frames<blank_frame):
                clear()
        elif route:clear()
        elif prepare and owner_pid==pid:
            stage(target,stamp,seq)
        if not slow_poll and now-idle_since>=1:
            timer.setInterval(30)
            slow_poll=True
    last_fact_clock=-1.0
    last_bind=None
    unstable_since=None
    first_show=True
    idle_since=None
    slow_poll=False
    last_style=None
    last_cursor=None
    def update():
        nonlocal first_show,live_song,song_clock,song_cue,pending_redraw,last_spectrum,motion_active
        nonlocal open_at,presented_at,last_catchup,last_notice_gap,last_music_probe
        nonlocal cache_seq,cache_data,cache_model,cache_police
        nonlocal idle_since,slow_poll,last_style,last_cursor
        nonlocal unstable_since,waiting,reshown
        nonlocal last_probe,last_bind,last_fact_clock,preview_key,cycle_sec,blank_until
        nonlocal route,rect,key,ready,last_ms,police_key,previous_box
        if fields[1] or wait(parent,0)!=258:
            clear();app.quit();return
        seq=fields[0]
        # The blank grace interval checks just the header. A lost foreground,
        # stale packet, stopped parent or failed presentation must never linger.
        if not (seq&1) and not fields[8] and seq==fields[0]:
            unstable_since=None
            idle(seq)
            return
        if slow_poll:
            timer.setInterval(12)
            slow_poll=False
        idle_since=None
        reused=bool(seq and seq==cache_seq and cache_data is not None)
        data=None if seq&1 else cache_data if reused else C.string_at(base,packet_bytes)
        if data is None or seq!=fields[0]:
            now=time.monotonic()
            if unstable_since is None:unstable_since=now
            elif now-unstable_since>0.45 and (route or view.isVisible()):clear()
            return
        unstable_since=None
        v=struct.unpack_from("<21I",data)
        target=v[5]+(v[6]<<32)
        nxt=v[8];ms=v[9]
        if v[4]!=pid or not nxt or not target_ok(target,v[7]):
            clear();return
        pos=placement(target)
        if pos is None:clear();return
        _,_,cw,ch=pos
        if nxt!=1 or not data[24856]:hud15_4.reset()
        if not reused:
            cache_seq,cache_data=seq,data
            cache_model=cache_police=None
        waking=not route
        parked=bool(blank_until and view.isVisible())
        blank_until=0
        initial=time.perf_counter() if first_show else 0
        if waking:
            open_at=(time.perf_counter(),"first" if first_show else "reuse" if parked else "wake")
        live_song=nxt==1 and bool(data[8416])
        if live_song:
            song_cue=struct.unpack_from("<I",data,24812)[0]
            song_clock=struct.unpack_from("<I",data,24824)[0]
        if route==nxt==3 and last_ms>ms:
            cycle_sec+=12
            key=None
        if route!=nxt:
            pending_redraw=None
            if 2 in (route,nxt): log("PF8 route %d -> %d frame %d"%(route,nxt,frames))
            cycle_sec=0
            root.setProperty("route",0)
            police_key=None;previous_box=None;preview_key=None
            last_style=last_cursor=None
            root.setProperty("policeData",{})
            waiting=None;reshown=False
            key=None;route=nxt; ready=frames+1;fields[3]=0
        if not reused or last_spectrum is None:
            spectrum=spectrum_config(data)
            if spectrum!=last_spectrum:
                root.setProperty("spectrum",list(spectrum))
                motion_active=spectrum[0]!=4 and bool(spectrum[2] and spectrum[3])
                last_spectrum=spectrum
        style=data[38260:38272]
        if style!=last_style:
            bg,ink,voice=struct.unpack("<3I",style)
            root.setProperty("voiceInk",voice)
            root.setProperty("cardBg",bg)
            last_style=style
        bind=struct.unpack_from("<4I",data,38244)
        if bind!=last_bind:
            root.setProperty("shortcuts",list(bind))
            last_bind=bind
        if bool(root.property("hint"))!=bool(data[38164]):
            root.setProperty("hint",bool(data[38164]))
        last_ms=ms
        if nxt==2:
            k=(ms,data[38156:38272],data[24836:24860],data[40:84],data[8292:8428])
            if key!=k:
                root.setProperty("clock",4.5)
                new_preview=(data[38256]&7,data[24836:24856],data[38156:38164],data[38168:38172],data[38184:38188],data[38192:38196])
                if new_preview!=preview_key:
                    root.setProperty("policeData",police_preview(data,4500,True))
                    preview_key=new_preview
                root.setProperty("guideState",ms)
                model=unpack_scene(data,v,music,editing=True)
                tab=struct.unpack_from("<I",data,38184)[0]
                root.setProperty("dialogue",model)
                root.setProperty("lyricMs",4200 if tab==4 else -1)
                root.setProperty("panelData",list(struct.unpack_from("<12I6f",data,38172)))
        elif nxt==3:
            k=(ms//3600,ms>=10600)
            if key!=k or cycle_sec+ms/1000-last_fact_clock>=.10:
                last_fact_clock=cycle_sec+ms/1000
                root.setProperty("clock",last_fact_clock)
            if key!=k:
                root.setProperty("policeData",police_preview(data,ms,offset=cycle_sec))
        else:
            box=struct.unpack_from("<4f",data,8276)
            if detector and not ms and (v[17] or v[18] or (data[8408] and data[8316]>=60)) and not box[2]:
                box=detector.poll(target,cw,ch)
            if box!=previous_box:
                root.setProperty("obstacle",list(box))
                previous_box=box
            if cache_police is None:cache_police=live_police_key(data)
            phase15=data[40968+196] if data[24856] and data[40968+192:40968+196]==b'51WV' else 0
            bits15=hud15_4.poll(target,v[7],pos,phase15) if phase15 else 0
            if not phase15:hud15_4.reset()
            pk=(cache_police,bits15)
            now=time.monotonic()-epoch
            if data[24856] and (pk!=police_key or now-last_fact_clock>=.10):
                last_fact_clock=now
                root.setProperty("clock",now)
            if (pk!=police_key or (police.radio_until and now>=police.radio_until)
                or (police.point and police.status.get("location",{}).get("kind")=="known"
                    and "displayLocation" not in police.status and now-police.status["location"]["updatedAt"]>15)):
                root.setProperty("policeData",decorate15(police.read(data,now),bits15,now,bool(data[38256]&4)))
                police_key=pk
            # Playback advances without replacing the dialogue model or restarting the wheel.
            cursor=song_clock if live_song else -1
            if cursor!=last_cursor:
                root.setProperty("lyricMs",cursor)
                last_cursor=cursor
            if cache_model is None:cache_model=live_model_key(data,v)
            k=cache_model
            if key!=k:
                root.setProperty("dialogue",unpack_scene(data,v,music))
                root.setProperty("test",bool(data[8424]))
        key=k
        if first_show: before_route=time.perf_counter()
        if waking and not root.isVisible():root.setVisible(True)
        if root.property("route")!=nxt:root.setProperty("route",nxt)
        if first_show:before_window=time.perf_counter()
        if pos!=rect:
            begun=time.perf_counter()
            prepared=native_surface and (not first_show or (pos==staged_rect and staged_target==target)) and geometry_matches(pos)
            if not prepared and not move(hwnd,-1,*pos,0x0010|0x0200):clear();return
            placed=time.perf_counter()
            if not view.isVisible():
                if (fields[1] or fields[8]!=nxt or not target_ok(target,fields[7]) or
                    (fields[5]+(fields[6]<<32))!=target or wait(parent,0)!=258):
                    clear();return
                view.show()
            shown=time.perf_counter()
            if native_surface and not geometry_matches(pos):
                if not move(hwnd,-1,*pos,0x0010|0x0200):clear();return
            rect=pos
            if first_show or shown-begun>=.08:
                log("R3 window wall32=%d staged=%d move_ms=%.1f show_ms=%.1f"%(ticks(),bool(prepared),1000*(placed-begun),1000*(shown-placed)))
            log("client=%s DPR=%.2f"%(pos,view.devicePixelRatio()))
        if first_show:
            first_show=False
            log("A16R1 first wall32=%d model_ms=%.1f route_ms=%.1f window_ms=%.1f"%(ticks(),1000*(before_route-initial),1000*(before_window-before_route),1000*(time.perf_counter()-before_window)))
        # After an event-loop stall, coalesce all missed positions into the
        # newest packet and request just one fresh swap. Do not forge an ACK.
        ts=time.monotonic()
        if (nxt==1 and not waking and open_at is None and last_tick_gap>=.12 and ts-last_catchup>=.75
            and ts-last_swap>=.10 and view.isExposed() and fields[8]==nxt and not fields[1]
            and ((ticks()-v[7])&0xffffffff)<120):
            last_catchup=last_music_probe=ts
            ready=frames+1;fields[3]=0
            presented_at=time.perf_counter()
            nudge()
            if ts-last_notice_gap>=2:
                last_notice_gap=ts
                log("R3 refresh wall32=%d loop_ms=%.1f age_ms=%d"%(ticks(),1000*last_tick_gap,(ticks()-v[7])&0xffffffff))
        if monitor(time.monotonic()) and fields[8]==route and seq==fields[0]:
            if route==2 and fields[3]!=2:log("PF8 F1 presented frame %d"%frames)
            fields[2]=ticks();fields[3]=route
    last_tick=last_notice=last_tick_gap=0.
    last_packet=None
    stale_reported=False
    in_tick=False
    def tick():
        nonlocal in_tick
        nonlocal last_tick,last_notice,last_packet,stale_reported,last_tick_gap
        nonlocal perf_route,perf_start,perf_peak
        if in_tick:return
        in_tick=True
        try:
            t=time.perf_counter()
            loop_ms=(t-last_tick)*1000 if last_tick else 0.
            last_tick_gap=loop_ms/1000
            last_tick=t
            # Read the existing producer clock without copying an idle payload.
            seq=fields[0]
            stamp,mode=fields[7],fields[8]
            packet_age=packet_gap=0
            stable=not (seq&1) and seq==fields[0]
            if stable and stamp:
                packet_age=(ticks()-stamp)&0xffffffff
                if packet_age>0x7fffffff:packet_age=0
                if last_packet is not None:
                    packet_gap=(stamp-last_packet)&0xffffffff
                    if packet_gap>0x7fffffff:packet_gap=0
                last_packet=stamp
            elif stable:
                last_packet=None
            update()
            end=time.perf_counter()
            cost=(end-t)*1000
            if stable and stamp:
                stale=packet_age>=250
                if (cost>=100 or loop_ms>=250 or (stale and not stale_reported) or packet_gap>=250) and end-last_notice>=.5:
                    log("R1 timing route=%d wall32=%d loop_ms=%.1f update_ms=%.1f packet_age_ms=%d observed_stamp_gap_ms=%d swap_age_ms=%d"%(mode,ticks(),loop_ms,cost,packet_age,packet_gap,1000*(time.monotonic()-last_swap) if last_swap else -1))
                    last_notice=end
                stale_reported=stale
            elif stable:
                stale_reported=False
            active=route if route in (2,3) or (route==1 and police_key) else 0
            if active!=perf_route or (active and end-perf_start>=2):
                if perf_route:
                    stamps=swaps.copy()
                    gaps=sorted((b-a)*1000 for a,b in zip(stamps,list(stamps)[1:])) or [0.]
                    log("PF8 route=%d next=%d swaps=%d gap_p95=%.1f gap_max=%.1f over33=%d update_max=%.1f ms"%(perf_route,active,len(stamps),gaps[int(.95*(len(gaps)-1))],gaps[-1],sum(g>33.4 for g in gaps),perf_peak))
                swaps.clear()
                perf_start=end
                perf_route=active
                perf_peak=0.
            if active:perf_peak=max(perf_peak,1000*(end-t))
        except Exception:
            log(traceback.format_exc());clear();app.quit()
        finally:
            in_tick=False
    timer=QTimer();timer.setTimerType(Qt.PreciseTimer);timer.timeout.connect(tick);timer.start(12)
    # The existing timer also covers an older producer, a missed wake and a
    # failed notifier. A signalled event is not proof of a presented frame.
    wake_handle=api(kernel,"OpenEventW",H,D,B,W.LPCWSTR)(0x100000,False,name+"_wake")
    notifier=None
    if wake_handle:
        try:
            from PySide6.QtCore import QWinEventNotifier
            @Slot()
            def on_visibility():
                if not in_tick and (fields[1] or fields[8]!=route):
                    tick()
            from shiboken6 import VoidPtr
            notifier=QWinEventNotifier(VoidPtr(wake_handle),app)
            notifier.activated.connect(on_visibility)
            notifier.setEnabled(True)
            log("R3 wake notifier=%d"%notifier.isEnabled())
        except Exception as exc:
            if notifier is not None:notifier.setEnabled(False)
            log("R3 wake fallback "+str(exc))

    log("Beta2-R2 ready pid=%d parent=%d"%(os.getpid(),pid))
    app.exec()
    hud15_4.stop()
    timer.stop()
    if notifier is not None:notifier.setEnabled(False)
    if wake_handle:api(kernel,"CloseHandle",B,H)(wake_handle)
    fields[3]=0
    guard.close()
    api(kernel,"UnmapViewOfFile",B,H)(base)
    for handle in (mapping,parent):api(kernel,"CloseHandle",B,H)(handle)

if __name__=="__main__":
    try:main()
    except Exception:
        log(traceback.format_exc())
        sys.exit(1)
