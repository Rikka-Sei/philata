# Search: [[ search.query ]]

## Collections
[% for item in collections %]=> /collections/[[ item.slug ]] [[ item.title ]]
[% endfor %]

## Stamps
[% for item in stamps %]=> /stamps/[[ item.id ]] [[ item.title ]]
[% endfor %]
