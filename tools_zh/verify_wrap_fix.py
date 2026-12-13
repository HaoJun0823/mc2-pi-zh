# -*- coding: utf-8 -*-
"""V7 验证: 折行绘制时跳过控制字符, 消除行尾 □"""
def utf8_next(b,pos,count):
    c=b[pos]
    if c<0x80: return c,pos+1
    if 0xC2<=c<=0xDF and pos+1<count and 0x80<=b[pos+1]<=0xBF:
        return ((c&0x1F)<<6)|(b[pos+1]&0x3F),pos+2
    if 0xE0<=c<=0xEF and pos+2<count and 0x80<=b[pos+1]<=0xBF and 0x80<=b[pos+2]<=0xBF:
        return ((c&0xF)<<12)|((b[pos+1]&0x3F)<<6)|(b[pos+2]&0x3F),pos+3
    return 0xFFFD,pos+1

def draw_span(seg, skip_control):
    """模拟绘制循环, 返回绘制出的码点列表"""
    segb=seg.encode('utf-8');b=0;drawn=[]
    while b<len(segb):
        cp,step=utf8_next(segb,b,len(segb))
        if skip_control and cp<32:   # V7修复
            b=step; continue
        drawn.append(cp);b=step
    return drawn

# 截图真实段落
spans=[
 "David Renard 的優異服役經歷就是他這個人最重要的價值，身為一名戰場指揮官與軍校教官，他的洞察力與迅速分析的能力使他在同儕中享有盛名。\n",
 "\n西元 3038 年展開軍事生涯，第一次參加水戰鬥是在 Theodore Kurita 與 Davion 家族聯軍攻擊氏族之役。\n",
 "在虛新恩，有心細的 Susan Kelly 輔佐下他指揮傭兵部隊凱爾獵犬，阻擋壓倒性數目的新星貓氏族的進攻。\n",
 "25 71 年衝突減緩，人類稍獲喘息，\n",
]
print("=== V7 折行绘制验证（不启动游戏）===")
print()
for i,seg in enumerate(spans):
    before=draw_span(seg,False)
    after=draw_span(seg,True)
    bad_before=sum(1 for c in before if c in (10,13))
    bad_after=sum(1 for c in after if c in (10,13))
    print("段落%d: 修复前画出%d个换行=>%d个□, 修复后画出%d个换行=>%d个□"%(i,bad_before,bad_before,bad_after,bad_after))
    print("       末字符 修复前=U+%04X 修复后=U+%04X"%(before[-1] if before else 0, after[-1] if after else 0))
print()
allclean=all(not any(c in (10,13) for c in draw_span(s,True)) for s in spans)
print("结论:", "PASS - 所有换行控制字符不再被绘制, 行尾□消失" if allclean else "FAIL")
