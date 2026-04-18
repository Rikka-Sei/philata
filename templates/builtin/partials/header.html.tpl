<!DOCTYPE html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>[[ page.title ]]</title>
</head>
<body>
  <header>
    <h1>[[ site.title ]]</h1>
    <nav>
[% for item in nav_items %]      <a href="[[ item.href ]]">[[ item.label ]]</a>
[% endfor %]    </nav>
  </header>
  <main>
