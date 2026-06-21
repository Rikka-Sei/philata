# [[ stamp.title ]]

[% if stamp.description %][[ stamp.description ]]
[% endif %][% if stamp.image_path %]=> /media/[[ stamp.image_path ]] 图片：[[ stamp.title ]]
[% endif %]=> /collections/[[ collection.slug ]] 返回收藏 [[ collection.title ]]
