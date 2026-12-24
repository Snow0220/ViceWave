    phase=s.get('phase15',0)
    if phase:
        s.pop('displayLocation',None)
        s.pop('location',None)
    if fields[7] and (phase in (1,2,3,6) or (not phase and s.get('visual',{}).get('state')=='lost')):
        direction,_,rest=fields[7].partition('|')
        meters,_,street=rest.partition('|')
        if direction in tuple('01234567') and meters.isdigit():
            area=street.startswith('~')
            street=street[1:] if area else street
            label=street+('一带' if area else '附近') if street else ''
            offset=''
            if not phase and int(meters)>=20:
                offset=('北','东北','东','东南','南','西南','西','西北')[int(direction)]+'约'+meters+'米'
            place=' · '.join(filter(None,(label,offset)))
            if place:
                s['displayLocation']=dict(place=place,kind='incident' if phase in (1,2) else 'lastTracked',role={1:'incident',2:'visual'}.get(phase,'last_seen'),updatedAt=now)

