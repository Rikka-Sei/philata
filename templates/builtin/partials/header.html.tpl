<!DOCTYPE html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>[[ page.title ]] · [[ site.title ]]</title>
  <link rel="stylesheet" href="/assets/theme.css">
</head>
<body>
  <a class="skip" href="#main">跳到主内容</a>
  <header class="masthead">
    <div class="masthead-inner">
      <a class="wordmark" href="/">[[ site.title ]]</a>
      <p class="tagline">邮票收藏馆</p>
    </div>
    <nav class="site-nav">
[% for item in nav_items %]      <a href="[[ item.href ]]">[[ item.label ]]</a>
[% endfor %]    </nav>
  </header>
  <main id="main" class="page">
