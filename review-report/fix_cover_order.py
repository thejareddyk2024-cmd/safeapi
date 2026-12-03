from docx import Document
from docx.oxml import OxmlElement
from pathlib import Path
p=Path('review-report/SafeAPI_Project_Review_3.docx'); d=Document(p); body=d._element.body
# Pull the cover block currently appended after the report and move it to the front.
paras=d.paragraphs; start=next(i for i,x in enumerate(paras) if x.text=='PROJECT REVIEW 3')
cover=[]
for child in list(body)[start:]:
 if child.tag.endswith('}sectPr'): continue
 cover.append(child)
# Remove from end then insert before the current report body.
for el in cover: body.remove(el)
for i,el in enumerate(cover): body.insert(i,el)
d.save(p); print('cover restored before report')
