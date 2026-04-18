# [[ collection.title ]]

Slug: [[ collection.slug ]]
[% if collection.description %]
[[ collection.description ]]
[% endif %]
[% for item in stamps %]=> /stamps/[[ item.id ]] [[ item.title ]]
[% endfor %]
