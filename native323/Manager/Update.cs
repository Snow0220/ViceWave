using System;
using System.IO;
using System.Net;
using System.Linq;
using System.Text;
using System.Threading;
using System.Security.Cryptography;
using System.Text.RegularExpressions;
sealed partial class Manager {
 const string Repository="Snow0220/ViceWave";
 const string Channel="https://raw.githubusercontent.com/"+Repository+"/main/updates/stable.txt";
 const long Cap=1024L*1024*1024;
 static Stream Embedded(string name){return typeof(Manager).Assembly.GetManifestResourceStream(name);}
 static string Digest(Stream s){using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(s)).Replace("-","");}
 sealed class Release {
  public string version,notes,hash,downloadHash,url;
  public long size,bytes;
  public bool delta;
  public static Release Read(string raw){
   string[] x=raw.Replace("\r","").TrimEnd('\n').Split('\n');
   Require(x.Length>=9&&x[0]=="ViceWave/Delta1","更新清单格式不正确");
   Require(Regex.IsMatch(x[1],@"\A3\.[0-9]{1,4}\.[0-9]{1,4}\z"),"仅支持正式版更新");
   int cmp=new Version(x[1]).CompareTo(new Version(3,2,3));
   if(cmp<=0)return null;
   var r=new Release{version=x[1],notes=String.Join("\n",x.Skip(8)),hash=x[2],size=long.Parse(x[3])};
   Require(r.notes.Length<=360&&r.size>0&&r.size<=Cap&&new[]{2,4,5}.All(i=>Regex.IsMatch(x[i],@"\A[A-F0-9]{64}\z"))&&x[7]=="notes","无效的发布信息");
   using(var s=Embedded("Index.txt"))r.delta=Digest(s)==x[4];
   r.bytes=r.delta?long.Parse(x[6]):r.size;
   Require(r.bytes>0&&r.bytes<=Cap,"更新文件大小无效");
   r.downloadHash=r.delta?x[5]:r.hash;
   r.url="https://github.com/"+Repository+"/releases/download/v"+r.version+(r.delta?"/ViceWave.delta":"/ViceWave.Manager.exe");
   return r;
  }
 }
 static void Fetch(string url,Stream dest,long limit,CancellationToken token,Action<long> progress){
  Uri uri=new Uri(url);
  for(int hop=0;hop<5;hop++){
   Require(uri.Scheme=="https"&&uri.IsDefaultPort&&new[]{"github.com","raw.githubusercontent.com","release-assets.githubusercontent.com","objects.githubusercontent.com","github-releases.githubusercontent.com"}.Contains(uri.Host),"更新地址未通过检查");
   var req=(HttpWebRequest)WebRequest.Create(uri);
   req.UserAgent="ViceWave/3.2.0";req.AllowAutoRedirect=false;req.Timeout=12000;req.ReadWriteTimeout=20000;
   using(token.Register(req.Abort))
   using(var resp=(HttpWebResponse)req.GetResponse()){
    if((int)resp.StatusCode>=300&&(int)resp.StatusCode<400){uri=new Uri(uri,resp.Headers["Location"]);continue;}
    Require(resp.StatusCode==HttpStatusCode.OK&&resp.ContentLength<=limit,"服务器响应异常");
    using(var s=resp.GetResponseStream()){
     byte[] buf=new byte[65536];int n;
     while((n=s.Read(buf,0,buf.Length))>0){
      token.ThrowIfCancellationRequested();Require(dest.Position+n<=limit,"下载超过预期大小");
      dest.Write(buf,0,n);progress(dest.Position);
     }
    }
    return;
   }
  }
  throw new IOException("更新重定向过多");
 }
 static void Space(Release r,long available){
  Require(available>=r.size+(r.delta?r.bytes:0)+1048576,"磁盘空间不足，请先释放空间再重试。");
 }
 static void Signature(byte[] raw,byte[] sig,string key){
  using(var rsa=new RSACryptoServiceProvider(new CspParameters(24){Flags=CspProviderFlags.CreateEphemeralKey})){
   rsa.PersistKeyInCsp=false;rsa.FromXmlString(key);
   Require(rsa.VerifyData(raw,"SHA256",sig),"更新签名验证失败");
  }
 }
 static Release Authenticated(byte[] raw,byte[] sig,string key){
  Signature(raw,sig,key);
  return Release.Read(new UTF8Encoding(false,true).GetString(raw));
 }
 static Release ReadChannel(byte[] envelope){
  Require(envelope.Length<=8192,"更新清单过大");
  string[] part=Encoding.ASCII.GetString(envelope).Replace("\r\n","\n").TrimEnd('\n').Split('\n');
  Require(part.Length==3&&part[0]=="ViceWave/SignedBeta1","更新清单格式不正确");
  using(var key=Embedded("publisher.xml")){
   Require(key!=null,"此安装器未配置发布公钥。");
   try{
    byte[] raw=Convert.FromBase64String(part[1]),sig=Convert.FromBase64String(part[2]);
    Require(raw.Length<=4096&&sig.Length==384,"更新签名长度异常");
    return Authenticated(raw,sig,new StreamReader(key).ReadToEnd());
   }catch(FormatException){throw new InvalidDataException("更新清单编码错误");}
  }
 }
 static Release CheckOnline(){
  ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
  using(var m=new MemoryStream()){
   try{Fetch(Channel,m,8192,CancellationToken.None,n=>{});}
   catch(WebException e){using(var res=e.Response as HttpWebResponse){if(res!=null&&res.StatusCode==HttpStatusCode.NotFound)throw new InvalidDataException("Beta 更新频道暂未发布");}throw;}
   return ReadChannel(m.ToArray());
  }
 }
 // A delta can only copy literal bytes or spans of our embedded Content.bin.
 static void Expand(Stream patch,Stream output,long limit,CancellationToken token){
  using(var content=Embedded("Content.bin"))
  using(var reader=new BinaryReader(patch)){
   Require(reader.ReadInt32()==0x31445756,"更新格式错误");
   byte[] buf=new byte[65536];int count=0;
   while(patch.Position<patch.Length){
    token.ThrowIfCancellationRequested();
    long offset=reader.ReadInt64(),length=reader.ReadInt64();
    Require(++count<=16384&&offset>=-1&&length>0&&length<=limit-output.Position,"增量范围错误");
    var input=patch;
    if(offset>=0){Require(offset<=content.Length-length,"资源范围错误");content.Position=offset;input=content;}
    while(length>0){
     token.ThrowIfCancellationRequested();int n=input.Read(buf,0,(int)Math.Min(buf.Length,length));
     if(n==0)throw new EndOfStreamException();output.Write(buf,0,n);length-=n;
    }
   }
   Require(output.Position==limit,"更新包不完整");
  }
 }
 static string Prepare(Release r,string folder,CancellationToken token,Action<Stream> download,Action verify){
  token.ThrowIfCancellationRequested();Space(r,new DriveInfo(Path.GetPathRoot(folder)).AvailableFreeSpace);
  Directory.CreateDirectory(folder);CheckTree(folder);
  string dir=Path.Combine(folder,Guid.NewGuid().ToString("N"));
  Directory.CreateDirectory(dir);CheckTree(dir);
  string path=Path.Combine(dir,"download.tmp"),tmp=Path.Combine(dir,"build.tmp"),ready=Path.Combine(dir,"ViceWave.Manager.exe");
  try{
   using(var f=new FileStream(path,FileMode.CreateNew,FileAccess.ReadWrite,FileShare.None)){
    download(f);token.ThrowIfCancellationRequested();verify();f.Position=0;
    Require(f.Length==r.bytes&&Digest(f)==r.downloadHash,"下载校验失败");
    if(r.delta){
     f.Position=0;using(var target=new FileStream(tmp,FileMode.CreateNew))Expand(f,target,r.size,token);
    }
   }
   string src=r.delta?tmp:path;
   Require(new FileInfo(src).Length==r.size&&Hash(src)==r.hash,"新版文件校验失败");
   token.ThrowIfCancellationRequested();File.Move(src,ready);return ready;
  }finally{try{File.Delete(path);File.Delete(tmp);Directory.Delete(dir,false);}catch(IOException){}catch(UnauthorizedAccessException){}}
 }
}
