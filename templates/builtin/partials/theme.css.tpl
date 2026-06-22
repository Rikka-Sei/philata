/*
 * Philata 默认主题（editorial / 数字档案风）。
 *
 * 这是「主题」本体：要换皮肤，在配置的 override 目录放一份同名
 * partials/theme.css.tpl 即可覆盖，无需改动任何页面结构模板。
 * 本文件经模板引擎以不转义模式渲染：普通 CSS 原样输出。
 * 注意：模板插值标记不要在本文件中作为 CSS 字面量出现。
 */
:root{
  --bg:#fbfaf7;--paper:#fff;--ink:#1b1b1a;--muted:#6f6b62;
  --accent:#1f3a68;--accent-soft:#eef1f7;--rule:#ddd8cb;--danger:#8a2b2b;
  --serif:Georgia,"Times New Roman","Songti SC","Noto Serif CJK SC",serif;
  --mono:"SFMono-Regular","JetBrains Mono","DejaVu Sans Mono",ui-monospace,monospace;
  --measure:42rem;--wide:64rem;
}
*{box-sizing:border-box}
html{font-size:17px}
body{margin:0;min-height:100vh;display:flex;flex-direction:column;background:var(--bg);color:var(--ink);font-family:var(--serif);
  line-height:1.65;-webkit-font-smoothing:antialiased;text-rendering:optimizeLegibility}
a{color:var(--accent);text-underline-offset:2px;text-decoration-thickness:1px}
a:hover{text-decoration-thickness:2px}
img{max-width:100%;height:auto;display:block}
.skip{position:absolute;left:-999px}
.skip:focus{left:1rem;top:1rem;background:var(--paper);padding:.5rem 1rem;border:1px solid var(--accent)}
.topbar{width:100%;max-width:var(--wide);margin:0 auto;padding:1.5rem 1.5rem 0}
.site-nav{display:flex;gap:1.5rem;flex-wrap:wrap;font-family:var(--mono);font-size:.7rem;letter-spacing:.18em;text-transform:uppercase}
.site-nav a{color:var(--muted);text-decoration:none}
.site-nav a:hover{color:var(--accent)}
.page{flex:1 0 auto;width:100%;max-width:var(--wide);margin:0 auto;padding:3rem 1.5rem 4.5rem}
.page.wide{max-width:var(--wide)}
h1,h2,h3{font-family:var(--serif);line-height:1.2;font-weight:700}
h1{font-size:2.8rem;line-height:1.04;letter-spacing:-.015em;margin:0 0 .5rem}
h2{font-size:1.4rem;margin:2.2rem 0 .8rem;padding-bottom:.3rem;border-bottom:1px solid var(--rule)}
h3{font-size:1.1rem;margin:1.4rem 0 .5rem}
p{margin:.6rem 0}
.lede{color:var(--muted);font-size:1.05rem;margin:0 0 1.5rem;max-width:var(--measure)}
.eyebrow{font-family:var(--mono);font-size:.7rem;letter-spacing:.28em;text-transform:uppercase;color:var(--muted);margin:0 0 .6rem}
.meta{font-family:var(--mono);font-size:.72rem;color:var(--muted);letter-spacing:.04em}
.grid{display:grid;gap:1.2rem;grid-template-columns:repeat(auto-fill,minmax(15rem,1fr));list-style:none;padding:0;margin:1.4rem 0}
.card{background:var(--paper);border:1px solid var(--rule);padding:1.1rem 1.2rem}
.card h3{margin:0 0 .35rem;font-size:1.05rem}
.card a{text-decoration:none}
.card .meta{margin-top:.5rem;display:block}
.stamp-grid{display:grid;gap:1.2rem;grid-template-columns:repeat(auto-fill,minmax(12rem,1fr));list-style:none;padding:0;margin:1.4rem 0}
.stamp-figure{background:var(--paper);border:1px solid var(--rule);padding:.6rem;margin:0}
.stamp-figure figcaption{margin-top:.5rem;font-family:var(--mono);font-size:.72rem;color:var(--muted)}
.stamp-lead{display:inline-block;margin:1.6rem 0;border:1px solid var(--rule);padding:.7rem;background:var(--paper);max-width:100%}
.stamp-lead img{max-height:30rem;width:auto;max-width:100%}
.tags{display:flex;flex-wrap:wrap;gap:.5rem;padding:0;margin:1.2rem 0;list-style:none}
.tag{font-family:var(--mono);font-size:.74rem;padding:.2rem .55rem;background:transparent;color:var(--accent);text-decoration:none;border:1px solid var(--rule)}
.tag:hover{border-color:var(--accent)}
.facts{margin:1.2rem 0;border-top:1px solid var(--rule)}
.facts div{display:flex;gap:1rem;padding:.5rem 0;border-bottom:1px solid var(--rule)}
.facts dt{font-family:var(--mono);font-size:.72rem;text-transform:uppercase;letter-spacing:.1em;color:var(--muted);min-width:9rem}
.facts dd{margin:0}
.searchbar{display:flex;align-items:stretch;margin:1.4rem 0;max-width:34rem;border:1px solid var(--rule);background:var(--paper)}
.searchbar:focus-within{border-color:var(--accent);box-shadow:0 0 0 1px var(--accent)}
.searchbar input[type=search]{flex:1;border:0;background:transparent;font-family:var(--serif);font-size:1rem;padding:.55rem .75rem;color:var(--ink)}
.searchbar input[type=search]:focus{outline:none;box-shadow:none}
.searchbar button{border:0;border-left:1px solid var(--rule);background:transparent;color:var(--accent);font-family:var(--mono);font-size:.72rem;letter-spacing:.1em;text-transform:uppercase;padding:0 1.1rem;cursor:pointer}
.searchbar button:hover{background:var(--accent);color:#fff}
.stack-list{list-style:none;padding:0;margin:1.2rem 0}
.stack-list li{padding:.7rem 0;border-bottom:1px solid var(--rule)}
form.stack{max-width:34rem}
label{display:block;font-family:var(--mono);font-size:.72rem;text-transform:uppercase;letter-spacing:.1em;color:var(--muted);margin:1rem 0 .3rem}
input[type=text],input[type=search],input[type=password],input[type=email],input[type=file],textarea,select{
  width:100%;font-family:var(--serif);font-size:1rem;padding:.5rem .6rem;background:var(--paper);border:1px solid var(--rule);color:var(--ink)}
input[type=file]{padding:.35rem .6rem}
input[type=file]::file-selector-button{font-family:var(--mono);font-size:.72rem;letter-spacing:.08em;text-transform:uppercase;padding:.4rem .9rem;margin-right:.8rem;background:transparent;color:var(--accent);border:1px solid var(--accent);cursor:pointer}
input[type=file]::file-selector-button:hover{background:var(--accent);color:#fff}
textarea{min-height:7rem;resize:vertical}
input:focus,textarea:focus,select:focus{outline:none;border-color:var(--accent);box-shadow:0 0 0 1px var(--accent)}
button,.btn,.btn-ghost{font-family:var(--mono);font-size:.78rem;letter-spacing:.1em;text-transform:uppercase;padding:.5rem 1.1rem;background:transparent;color:var(--accent);border:1px solid var(--accent);cursor:pointer;text-decoration:none;display:inline-block}
button:hover,.btn:hover{background:var(--accent);color:#fff}
.btn-ghost{background:transparent;color:var(--accent)}
.btn-ghost:hover{background:var(--accent-soft)}
.checkbox{font-family:var(--serif);text-transform:none;letter-spacing:0;color:var(--ink);display:flex;gap:.5rem;align-items:center;margin:1rem 0}
.checkbox label{display:inline;font-family:var(--serif);font-size:1rem;text-transform:none;letter-spacing:0;color:var(--ink);margin:0}
.actions{display:flex;gap:.8rem;flex-wrap:wrap;margin:1.5rem 0 0}
.pagination{display:flex;gap:1rem;align-items:center;margin:2rem 0 0;font-family:var(--mono);font-size:.75rem;color:var(--muted);border-top:1px solid var(--rule);padding-top:1rem}
.notice{border-left:3px solid var(--accent);background:var(--accent-soft);padding:.8rem 1rem;margin:1.2rem 0}
.notice.error{border-color:var(--danger);background:#f7ecec}
.empty{color:var(--muted);font-style:italic;margin:1.4rem 0}
.site-footer{border-top:1px solid var(--rule);margin-top:4.5rem}
.footer-inner{max-width:var(--wide);margin:0 auto;padding:1.4rem 1.5rem;display:flex;justify-content:space-between;align-items:center;gap:1rem 1.4rem;flex-wrap:wrap;font-family:var(--mono);font-size:.68rem;letter-spacing:.14em;text-transform:uppercase;color:var(--muted)}
.footer-nav{display:flex;gap:1.4rem;flex-wrap:wrap}
.site-footer a{color:var(--muted);text-decoration:none}
.site-footer a:hover{color:var(--accent)}
