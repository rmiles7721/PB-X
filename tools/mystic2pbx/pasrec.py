"""Tiny reader for Free Pascal packed records (Mystic 1.12 A49 records.112)."""
import struct
def S(n): return ('S', n)          # String[n]  (n+1 bytes)
TYPES = {'B':1,'Bool':1,'W':2,'SI':2,'LI':4,'Card':4,'I64':8,'U64':8,'AF':4,'C':1}
def size(fields):
    t = 0
    for name, ty in fields:
        t += fsize(ty)
    return t
def fsize(ty):
    if isinstance(ty, tuple):
        if ty[0] == 'S': return ty[1] + 1
        if ty[0] == 'A': return ty[1] * fsize(ty[2])
        if ty[0] == 'R': return size(ty[1])
    return TYPES[ty]
def read(fields, b, off=0):
    out = {}
    for name, ty in fields:
        out[name] = val(ty, b, off)
        off += fsize(ty)
    return out
def val(ty, b, off):
    if isinstance(ty, tuple):
        if ty[0] == 'S':
            n = min(b[off], ty[1]); return b[off+1:off+1+n].decode('cp437')
        if ty[0] == 'A':
            s = fsize(ty[2]); return [val(ty[2], b, off+i*s) for i in range(ty[1])]
        if ty[0] == 'R': return read(ty[1], b, off)
    fmt = {'B':'<B','Bool':'<B','W':'<H','SI':'<h','LI':'<i','Card':'<I','I64':'<q','U64':'<Q','AF':'<I','C':'<c'}[ty]
    return struct.unpack_from(fmt, b, off)[0]

ADDR = [('Zone','W'),('Net','W'),('Node','W'),('Point','W')]
ECHONODE = [('Index','LI'),('Description',S(35)),('Active','Bool'),('Address',('R',ADDR)),
 ('Domain',S(8)),('ArcType',S(4)),('MailType','B'),('BinkHost',S(60)),('FtpPassive','Bool'),
 ('ProtType','B'),('BinkTimeout','W'),('BinkBlock','W'),('BinkMD5','B'),('FtpOutHost',S(60)),
 ('UNUSED','W'),('FtpOutLogin',S(20)),('FtpOutPass',S(20)),('FtpInDir',S(60)),('FtpOutDir',S(60)),
 ('MaxPKTSize','W'),('LastRecv','LI'),('LastSent','LI'),('LastReset','LI'),('InFiles','Card'),
 ('InSize','Card'),('OutFiles','Card'),('OutSize','Card'),('BinkPass',S(20)),('RouteInfo',S(128)),
 ('AreaFixPass',S(20)),('DirInDir',S(60)),('DirOutDir',S(60)),('LPKTDay','B'),('LPKTPtr','B'),
 ('BinkHideAKA','Bool'),('MaxARCSize','W'),('PKTPass',S(8)),('UseFileBox','B'),('OutFileBox',S(60)),
 ('TICPass',S(20)),('SecLevel','B'),('BinkIPType','B'),('Groups',('A',15,'W')),('AFlags','AF'),
 ('SysopName',S(30)),('UseSSL','B'),('CryptKey',S(20)),('FileBoxHold','LI'),('CrashErrors','W'),
 ('Flags','B'),('BinkPEscape','B'),('BinkULLimit','Card'),('BinkDLLimit','Card'),('Res',('A',17,'B'))]
MBASE = [('Index','W'),('Name',S(60)),('QWKName',S(13)),('NewsName',S(60)),('FileName',S(40)),
 ('Path',S(80)),('NetType','B'),('ReadType','B'),('ListType','B'),('ListACS',S(30)),('ReadACS',S(30)),
 ('PostACS',S(30)),('SysopACS',S(30)),('ListEACS',S(30)),('PostEACS',S(30)),('ColQuote','B'),
 ('ColText','B'),('ColTear','B'),('ColOrigin','B'),('ColKludge','B'),('NetAddr','B'),('Origin',S(50)),
 ('DefNScan','B'),('DefQScan','B'),('MaxMsgs','LI'),('MaxAge','W'),('Header',S(20)),('RTemplate',S(20)),
 ('LTemplate',S(20)),('Flags','LI'),('Created','LI'),('EchoTag',S(40)),('QwkNetID','LI'),
 ('QwkConfID','W'),('Res',('A',136,'B'))]
SECRET = {'BinkPass','AreaFixPass','PKTPass','TICPass','FtpOutPass','CryptKey','FtpOutLogin'}

OPTF = [('Ask','Bool'),('Desc',S(12)),('iType','B'),('iField','B'),('iMax','B')]
P = S(80); A = S(30)
CONFIG_HEAD = [('DataChanged',S(8)),('SystemCalls','LI'),('RESERVED','LI'),
 ('SystemPath',P),('DataPath',P),('LogsPath',P),('MsgsPath',P),('ThemePath',P),('Python2Lib',P),
 ('Python3Lib',P),('SemaPath',P),('InboundPath',P),('UnsecurePath',P),('OutboundPath',P),('AttachPath',P),
 ('BBSName',S(30)),('BBSLocation',S(30)),('SysopName',S(30)),('SysopPW',S(25)),('SystemPW',S(25)),
 ('FeedbackTo',S(30)),('Inactivity','W'),('DefStartMenu',S(20)),('DefThemeFile',S(20)),('DefTermMode','B'),
 ('DefScreenSize','B'),('DefScreenCols','B'),('ChatStart','B'),('ChatEnd','B'),('ChatFeedback','Bool'),
 ('ChatLogging','Bool'),('AcsSysop',A),('LocalCodePage','B'),('CfgTheme','B'),('QwkNetMenu',S(20)),
 ('LoginTime','B'),('LoginAttempts','B'),('PWAttempts','B'),('PWChange','W'),('PWInquiry','Bool'),
 ('UseMatrix','Bool'),('MatrixMenu',S(20)),('MatrixPW',S(25)),('MatrixAcs',A),('AcsInvisLogin',A),
 ('AcsSeeInvis',A),('AcsMultiLogin',A),('ThemeOnStart','Bool'),('MatrixLogin','Bool'),('StartCodePage','B'),
 ('AutoWhiteIP','B'),('SysopMacro',('A',8,S(60))),('UseStatusBar','Bool'),('StatusColor1','B'),
 ('StatusColor2','B'),('StatusColor3','B'),('AllowNewUsers','Bool'),('NewUserSec','SI'),('NewUserPW',S(25)),
 ('NewUserEMail','Bool'),('StartMGroup','W'),('StartFGroup','W'),('UseUSAPhone','Bool'),('UserNameFormat','B'),
 ('DefMsgPointers','B'),('DefPointerData','W'),('UserDateType','B'),('UserEditorType','B'),('UserHotKeys','B'),
 ('UserFullChat','B'),('UserFileList','B'),('UserReadType','B'),('UserMailIndex','B'),('UserReadIndex','B'),
 ('UserQuoteWin','B'),('UserProtocol','B')] + [(n,'Bool') for n in
 'AskTheme AskRealName AskAlias AskStreet AskCityState AskZipCode AskHomePhone AskDataPhone AskBirthdate AskGender AskEmail AskUserNote AskScreenSize AskScreenCols'.split()] + [
 ('AskCodePage','B'),('UserTagLines','B'),('OptionalField',('A',10,('R',OPTF))),
 ('MCompress','Bool'),('MColumns','B'),('MShowHeader','Bool'),('MShowBases','Bool'),('MaxAutoSig','B'),
 ('Origin',S(50)),('NetCrash','Bool'),('NetHold','Bool'),('NetKillSent','Bool'),('NetDirect','Bool'),
 ('ColorQuote','B'),('ColorText','B'),('ColorTear','B'),('ColorOrigin','B'),('ColorKludge','B'),
 ('AcsExtReply',A),('AcsFileAttach',A),('AcsNodeLookup',A),('AcsMsgUpload',A),('ForceNodeList','Bool'),
 ('AddANSITag','B'),('AddREPrefix','Bool'),('CreateSemaphore','B'),('AskMsgPost','B'),
 ('NetAddress',('A',50,('R',ADDR))),('NetPrimary',('A',50,'Bool')),('NetDomain',('A',50,S(8))),
 ('NetDesc',('A',50,S(25)))]
