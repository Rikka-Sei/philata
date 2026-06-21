  </main>
  <footer class="site-footer">
    <div class="footer-inner">
      <nav class="footer-nav">
[% for item in nav_items %]        <a href="[[ item.href ]]">[[ item.label ]]</a>
[% endfor %]      </nav>
      <a href="#main">回到顶部 ↑</a>
    </div>
  </footer>
</body>
</html>
