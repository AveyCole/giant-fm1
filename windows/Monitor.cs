using System;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Windows.Forms;
using System.Drawing;
using System.Drawing.Imaging;
using System.Diagnostics;
using System.Runtime.InteropServices;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.WinForms;

class MonitorForm : Form {
 const int W=800,H=600, N=W*H*4;
 MemoryMappedFile map;
 MemoryMappedViewAccessor mem;
 WebView2 view=new WebView2();
 Timer timer=new Timer();
 Process parent;
 bool grabbing,processing;
 int serial;
 byte[] pixels=new byte[N];
 string home=@"<!doctype html><meta charset=utf-8><style>
 body{margin:0;padding:68px;background:linear-gradient(135deg,#10282c,#111922);font:20px Segoe UI;color:#e7e4d8;min-height:464px}
 small{color:#7ee4c4;letter-spacing:4px}h1{font-weight:500;font-size:46px;margin:32px 0}
 input,button,a{font:21px Segoe UI;border:0;padding:17px;border-radius:9px}
 input{width:480px;background:#fff7e6;color:#203838}button{background:#8cdecb;color:#142f32;width:105px;cursor:pointer}
 a{display:inline-block;background:#253942;color:#fff;text-decoration:none;margin:24px 12px 40px 0}p{color:#a1bcc1;font-size:17px}
 </style><small>GIANT FM-1 &nbsp; / &nbsp; DESKTOP</small><h1>Studio browser</h1>
 <form><input autofocus placeholder='Search or enter a web address'><button>Go</button></form>
 <a href='https://www.youtube.com/'>YouTube</a><a href='https://www.google.com/'>Google</a><a href='https://github.com/AveyCole/giant-fm1'>Giant FM-1</a>
 <p>Tab to focus or leave the screen &nbsp; / &nbsp; F5 to return here</p>
 <script>document.querySelector('form').onsubmit=e=>{e.preventDefault();let v=document.querySelector('input').value.trim();if(v)location.href=/^https?:\/\//i.test(v)?v:/^[\w.-]+\.[a-z]+(\/\S*)?$/i.test(v)?'https://'+v:'https://www.google.com/search?q='+encodeURIComponent(v)}</script>";
 public MonitorForm(int pid){
  parent=Process.GetProcessById(pid);
  map=MemoryMappedFile.OpenExisting("Local\\GiantMonitor"+pid);
  mem=map.CreateViewAccessor();
  FormBorderStyle=FormBorderStyle.None;ShowInTaskbar=false;StartPosition=FormStartPosition.Manual;
  Bounds=new Rectangle(-20000,-20000,W,H);AutoScaleMode=AutoScaleMode.None;
  view.Dock=DockStyle.Fill;Controls.Add(view);
  timer.Interval=20;timer.Tick+=Tick;timer.Start();
  Shown+=async delegate{
   try{
    var env=await CoreWebView2Environment.CreateAsync(null,Path.Combine(Environment.CurrentDirectory,"MonitorProfile"));
    await view.EnsureCoreWebView2Async(env);
    var core=view.CoreWebView2;
    core.Settings.AreDefaultContextMenusEnabled=false;
    core.Settings.AreDevToolsEnabled=false;
    core.NewWindowRequested+=(s,e)=>{e.Handled=true;if(e.Uri.StartsWith("https://"))core.Navigate(e.Uri);};
    core.PermissionRequested+=(s,e)=>{e.State=CoreWebView2PermissionState.Deny;};
    core.DownloadStarting+=(s,e)=>e.Cancel=true;
    core.NavigationCompleted+=(s,e)=>mem.Write(20,1);
    core.NavigateToString(home);
   }catch(Exception e){File.WriteAllText("monitor-failure.txt",e.ToString());mem.Write(20,-1);Close();}
  };
 }
 long next;
 async void Tick(object sender,EventArgs ev){
  if(parent.HasExited||mem.ReadInt32(12)!=0){timer.Stop();Close();return;}
  var c=view.CoreWebView2;if(c==null||mem.ReadInt32(20)!=1)return;
  if(!processing){
   processing=true;
   try{
    while(mem.ReadInt32(8)!=mem.ReadInt32(4)){
     int r=mem.ReadInt32(8),i=64+(r%128)*16;
     int k=mem.ReadInt32(i),a=mem.ReadInt32(i+4),b=mem.ReadInt32(i+8);
     mem.Write(8,r+1);
     if(k==4)c.NavigateToString(home);
     if(k==5&&c.CanGoBack)c.GoBack();
     if(k==6)c.Reload();
     if(k==7)await c.CallDevToolsProtocolMethodAsync("Input.insertText","{\"text\":\"\\u"+a.ToString("x4")+"\"}");
     if(k==8){
      string key=a==8?"Backspace":"Enter";
      foreach(var type in new[]{"keyDown","keyUp"})await c.CallDevToolsProtocolMethodAsync("Input.dispatchKeyEvent","{\"type\":\""+type+"\",\"key\":\""+key+"\",\"code\":\""+key+"\",\"windowsVirtualKeyCode\":"+a+(a==13&&type=="keyDown"?",\"text\":\"\\r\"":"")+"}");
     }
     if(k<=3){
      string type=new[]{"mousePressed","mouseReleased","mouseMoved","mouseWheel"}[k];
      string args=k==3?"\"x\":400,\"y\":300,\"deltaX\":0,\"deltaY\":"+a:"\"x\":"+a+",\"y\":"+b+",\"button\":\"left\",\"clickCount\":1,\"buttons\":"+(k==1?0:1);
      await c.CallDevToolsProtocolMethodAsync("Input.dispatchMouseEvent","{\"type\":\""+type+"\","+args+"}");
     }
    }
   }catch(Exception){}finally{processing=false;}
  }
  if(grabbing||DateTime.UtcNow.Ticks<next)return;
  grabbing=true;next=DateTime.UtcNow.Ticks+(mem.ReadInt32(16)>0?500000:3000000);
  try{
   using(var stream=new MemoryStream()){
    await c.CapturePreviewAsync(CoreWebView2CapturePreviewImageFormat.Jpeg,stream);
    stream.Position=0;
    using(var img=Image.FromStream(stream))
    using(var bmp=new Bitmap(img,W,H)){
     var data=bmp.LockBits(new Rectangle(0,0,W,H),ImageLockMode.ReadOnly,PixelFormat.Format32bppArgb);
     Marshal.Copy(data.Scan0,pixels,0,N);bmp.UnlockBits(data);
     int frame=++serial;
     mem.WriteArray(4096+(frame%2)*N,pixels,0,N);mem.Write(0,frame);
    }
   }
  }catch(Exception){}finally{grabbing=false;}
 }
 [STAThread]static void Main(string[] args){
  try{Application.EnableVisualStyles();Application.Run(new MonitorForm(int.Parse(args[0])));}catch(Exception e){File.WriteAllText("monitor-failure.txt",e.ToString());}
 }
}
