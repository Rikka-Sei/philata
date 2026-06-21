# [[ collection.title ]]
[% if collection.description %]
[[ collection.description ]]
[% endif %]
共 [[ collection.stamp_count ]] 枚

[% for item in stamps %]=> /stamps/[[ item.id ]] [[ item.title ]]
[% endfor %]
